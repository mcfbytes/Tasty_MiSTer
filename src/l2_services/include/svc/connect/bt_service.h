// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <chrono>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#include "infra/error.h"
#include "infra/message_sum.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "os/connect/agent_ask.h"
#include "os/connect/bluez_agent.h"
#include "os/connect/bluez_client.h"
#include "os/connect/bluez_objects.h"
#include "os/connect/bt_addr.h"
#include "os/connect/bt_device_path.h"
#include "os/connect/bt_kind.h"
#include "os/connect/bt_radio.h"
#include "os/connect/dbus_connection.h"
#include "os/connect/dbus_header.h"
#include "os/connect/dbus_incoming.h"
#include "os/connect/dbus_message.h"
#include "os/connect/dbus_reader.h"
#include "os/connect/dbus_serial.h"
#include "os/connect/passkey.h"
#include "os/connect/pin_code.h"
#include "os/deadline.h"
#include "os/raw_monotonic_clock.h"
#include "svc/connect/bt_activity.h"
#include "svc/connect/bt_agent.h"
#include "svc/connect/bt_counters.h"
#include "svc/connect/bt_device_view.h"
#include "svc/connect/bt_failure.h"
#include "svc/connect/bt_inventory.h"
#include "svc/connect/bt_presence.h"
#include "svc/connect/bt_prompt.h"
#include "svc/connect/bt_prompt_session.h"
#include "svc/connect/bt_prompt_view.h"
#include "svc/connect/bt_radio_binding.h"
#include "svc/connect/bt_transport.h"
#include "svc/connect/bt_view.h"
#include "svc/connect/connect_fd_delta.h"
#include "svc/connect/connect_request.h"
#include "svc/connect/prompt_answer.h"
#include "svc/connect/prompt_gen.h"
#include "svc/connect/view_gen.h"

namespace mister::svc::connect {

template <class Bus, class Radio = os::connect::BtRadio>
class BasicBtService {
    TASTY_SEAT_RESIDENT(Connect);

public:
    using Connection = Bus;

    static constexpr std::chrono::seconds kPromptTimeout{30};
    static constexpr std::chrono::seconds kPairTimeout{60};

    static constexpr std::chrono::milliseconds kBootKickDelay{6000};

    static constexpr std::string_view kNameOwnerChanged{"NameOwnerChanged"};
    static constexpr std::string_view kInterfacesAdded{"InterfacesAdded"};
    static constexpr std::string_view kInterfacesRemoved{"InterfacesRemoved"};
    static constexpr std::string_view kPropertiesChanged{"PropertiesChanged"};
    static constexpr std::string_view kBlueZName{"org.bluez"};

    static constexpr std::string_view kAuthenticationFailed{"org.bluez.Error.AuthenticationFailed"};
    static constexpr std::string_view kAuthenticationRejected{
        "org.bluez.Error.AuthenticationRejected"
    };
    static constexpr std::string_view kAuthenticationCanceled{
        "org.bluez.Error.AuthenticationCanceled"
    };
    static constexpr std::string_view kConnectionAttemptFailed{
        "org.bluez.Error.ConnectionAttemptFailed"
    };
    static constexpr std::string_view kAlreadyExists{"org.bluez.Error.AlreadyExists"};

    explicit BasicBtService(
        std::string socket_path = std::string{Bus::kSystemBusSocket},
        Radio radio = Radio{}
    )
        : transport_(std::move(socket_path)),
          radio_(std::move(radio)) {}

    void on(const ConnectRequest::BtPage& request) noexcept {
        const bool was = pairing_page();
        page_ = request.mode;
        const bool now = pairing_page();
        auto_first_ = now && request.auto_first;
        discovery_wanted_ = now;
        if (!now) {
            auto_first_ = false;
            if (was)
                stop_discovery_go_ = true;
            drop_prompt();
        }
    }

    void on(const ConnectRequest::BtStopAutoFirst&) noexcept { auto_first_ = false; }

    void on(const ConnectRequest::BtPair& request) noexcept {
        auto_first_ = false;
        pair_go_ = request.addr;
    }

    void on(const ConnectRequest::BtCancelPair&) noexcept { cancel_pair_go_ = true; }

    void on(const ConnectRequest::BtConnect& request) noexcept { connect_go_ = request.addr; }

    void on(const ConnectRequest::BtDisconnect& request) noexcept { disconnect_go_ = request.addr; }

    [[nodiscard]] bool disconnect_pending() const noexcept { return disconnect_go_.has_value(); }

    void on(const ConnectRequest::BtRemove& request) noexcept { remove_go_ = request.addr; }

    void on(const ConnectRequest::BtRemoveAll&) noexcept { remove_all_go_ = true; }

    void on(const ConnectRequest::BtAnswer& request) noexcept {
        prompts_.note_answer(
            BtPromptSession::Answer{request.gen, request.answer, request.passkey, request.pin}
        );
    }

    void on(const ConnectRequest::BtResetAdapter&) noexcept { reset_adapter_go_ = true; }

    [[nodiscard]] ConnectFdDelta tick(os::RawMonotonicClock::time_point now) noexcept {
        ConnectFdDelta delta;
        run_radio(now);
        if (!transport_.connected() && !transport_.retiring_full())
            open_bus(delta);
        if (transport_.connected()) {
            if (transport_.bus().closed()) {
                retire_bus(delta);
            } else {
                drain(delta);
            }
        }
        if (transport_.connected() && transport_.bus().ready()) {
            begin_session();
            service(now);
        }
        publish();
        return delta;
    }

    void fds_removed() noexcept { transport_.drop_retired(); }

    void stop() noexcept {
        if (transport_.connected() && transport_.bus().ready()) {
            if (discovery_running_ && !inventory_.adapters_empty()) {
                (void)client().stop_discovery(inventory_.primary_adapter().path);
                discovery_running_ = false;
            }
            if (agent_registered_)
                (void)client().unregister_agent();
        }
        transport_.close();
        reset_after_bus_loss();
        publish();
    }

    [[nodiscard]] const BtView& view() const noexcept { return view_; }

    [[nodiscard]] const BtDeviceView& device_view() const noexcept { return device_view_; }

    [[nodiscard]] const BtPromptView& prompt_view() const noexcept { return prompt_view_; }

    [[nodiscard]] const BtCounters& counters() const noexcept { return counters_; }

    [[nodiscard]] const Radio& radio_for_test() const noexcept { return radio_; }

    static_assert(BtBus<Bus>, "the bus must satisfy the connection surface the clients speak");
    static_assert(
        BtRadioBinding<Radio>,
        "the radio must answer the probe, the reset and the cycle"
    );

private:
    void run_radio(os::RawMonotonicClock::time_point now) noexcept {
        if (!boot_due_)
            boot_due_ = os::Deadline::at_point(now + kBootKickDelay);
        if (!boot_spent_ && boot_due_->expired_at(now)) {
            boot_spent_ = true;
            const auto up = radio_.adapter_up();
            if (up && !*up)
                (void)radio_.cycle_usb();
        }
        if (reset_adapter_go_) {
            reset_adapter_go_ = false;
            (void)radio_.reset_adapter();
        }
    }

    void open_bus(ConnectFdDelta& delta) noexcept {
        if (!transport_.open(counters_))
            return;
        const ConnectFdDelta::Fd fd = link_fd();
        if (fd.open())
            delta.add(fd);
        inventory_.set_presence(BtPresence::NoDaemon);
    }

    [[nodiscard]] ConnectFdDelta::Fd link_fd() noexcept {
        if (!transport_.connected())
            return ConnectFdDelta::Fd{};
        const UniqueFd* fd = transport_.bus().fd();
        return fd ? ConnectFdDelta::Fd{fd->get()} : ConnectFdDelta::Fd{};
    }

    void retire_bus(ConnectFdDelta& delta) noexcept {
        if (!transport_.connected())
            return;
        const ConnectFdDelta::Fd fd = link_fd();
        if (!transport_.retire(counters_))
            return;
        if (fd.open())
            delta.remove(fd);
        reset_after_bus_loss();
    }

    void reset_after_bus_loss() noexcept {
        started_ = false;
        daemon_up_ = false;
        agent_registered_ = false;
        discovery_running_ = false;
        transport_.clear_pending();
        inventory_.clear();
        inventory_.set_presence(BtPresence::NoBus);
        prompts_.reset();
        clear_pair();
        activity_ = BtActivity::idle();
    }

    [[nodiscard]] os::connect::BluezClient client() noexcept {
        return os::connect::BluezClient{transport_.bus()};
    }

    void track(
        Ex<os::connect::DbusSerial> serial,
        BtOp op,
        os::connect::BtAddr addr = {}
    ) noexcept {
        transport_.track(std::move(serial), op, addr, counters_);
    }

    void drain(ConnectFdDelta& delta) noexcept {
        for (;;) {
            auto message = transport_.bus().poll();
            if (!message) {
                retire_bus(delta);
                return;
            }
            if (!message->has_value())
                return;
            handle_message(**message);
            if (!transport_.connected())
                return;
        }
    }

    void handle_message(const os::connect::DbusIncoming& message) noexcept {
        switch (message.header.type) {
            case os::connect::DbusHeader::Type::MethodReturn:
                handle_reply(message, false);
                break;
            case os::connect::DbusHeader::Type::Error:
                handle_reply(message, true);
                break;
            case os::connect::DbusHeader::Type::Signal:
                handle_signal(message);
                break;
            case os::connect::DbusHeader::Type::MethodCall:
                handle_call(message);
                break;
            case os::connect::DbusHeader::Type::kCount:
                break;
        }
    }

    void handle_reply(const os::connect::DbusIncoming& message, bool is_error) noexcept {
        const os::connect::DbusSerial serial = message.header.reply_serial();
        if (serial.value() == 0)
            return;
        if (const auto pending = transport_.take_pending(serial)) {
            apply_reply(*pending, message, is_error);
        }
    }

    void apply_reply(
        const typename BtTransport<Bus>::Pending& pending,
        const os::connect::DbusIncoming& message,
        bool is_error
    ) noexcept {
        switch (pending.op) {
            case BtOp::NameHasOwner:
                apply_name_has_owner(message, is_error);
                break;
            case BtOp::GetManagedObjects:
                apply_managed_objects(message, is_error);
                break;
            case BtOp::RegisterAgent:
                if (!is_error)
                    agent_registered_ = true;
                break;
            case BtOp::Pair:
                apply_pair(message, is_error, pending.addr);
                break;
            case BtOp::Trusted:
                apply_trusted(message, is_error, pending.addr);
                break;
            case BtOp::Connect:
                apply_connect(message, is_error, pending.addr);
                break;
            case BtOp::Disconnect:
                if (!is_error)
                    inventory_.set_connected(pending.addr, false);
                break;
            case BtOp::RemoveDevice:
                if (!is_error)
                    inventory_.drop_device(pending.addr);
                break;
            case BtOp::CancelPairing:
                break;
            case BtOp::StartDiscovery:
                discovery_running_ = !is_error;
                if (discovery_running_ && !activity_.busy()) {
                    activity_ = BtActivity::discovering();
                }
                break;
            case BtOp::StopDiscovery:
                discovery_running_ = false;
                if (!activity_.busy())
                    activity_ = BtActivity::idle();
                break;
            case BtOp::SetFilter:
            case BtOp::RequestDefaultAgent:
            case BtOp::UnregisterAgent:
            case BtOp::Ignore:
            case BtOp::kCount:
                break;
        }
    }

    void apply_name_has_owner(const os::connect::DbusIncoming& message, bool is_error) noexcept {
        if (is_error) {
            daemon_down();
            return;
        }
        const auto owned = os::connect::BluezClient::name_has_owner_reply(message);
        if (!owned) {
            counters_.decode_errors.add();
            daemon_down();
            return;
        }
        if (!*owned) {
            daemon_down();
            return;
        }
        daemon_up_ = true;
        request_objects();
        (void)track(client().register_agent(), BtOp::RegisterAgent);
        (void)track(client().request_default_agent(), BtOp::RequestDefaultAgent);
    }

    void apply_managed_objects(const os::connect::DbusIncoming& message, bool is_error) noexcept {
        if (is_error)
            return;
        auto objects = os::connect::BluezObjects::from_managed_objects(message);
        if (!objects) {
            counters_.decode_errors.add();
            return;
        }
        inventory_.replace(*objects);
        file_batteries(*objects);
        update_presence();
        maybe_auto_first();
    }

    void apply_pair(
        const os::connect::DbusIncoming& message,
        bool is_error,
        os::connect::BtAddr addr
    ) noexcept {
        if (is_error) {
            const std::string_view name = message.header.error_name();
            if (name == kAlreadyExists) {
                pair_succeeded(addr);
                return;
            }
            failure_ = failure_from(name);
            clear_pair();
            return;
        }
        pair_succeeded(addr);
    }

    void pair_succeeded(os::connect::BtAddr addr) noexcept {
        inventory_.set_paired(addr, true);
        if (auto path = device_path(addr)) {
            (void)track(client().write_device_trusted(*path), BtOp::Trusted, addr);
        } else {
            clear_pair();
        }
    }

    void apply_trusted(
        const os::connect::DbusIncoming& message,
        bool is_error,
        os::connect::BtAddr addr
    ) noexcept {
        if (is_error) {
            failure_ = failure_from(message.header.error_name());
            clear_pair();
            return;
        }
        inventory_.set_trusted(addr, true);
        if (auto path = device_path(addr)) {
            activity_ = BtActivity::connecting(addr);
            (void)track(client().connect_device(*path), BtOp::Connect, addr);
        } else {
            clear_pair();
        }
    }

    void apply_connect(
        const os::connect::DbusIncoming& message,
        bool is_error,
        os::connect::BtAddr addr
    ) noexcept {
        if (is_error) {
            failure_ = failure_from(message.header.error_name());
            clear_pair();
            return;
        }
        inventory_.set_connected(addr, true);
        failure_ = BtFailure::None;
        clear_pair();
    }

    [[nodiscard]] static BtFailure failure_from(std::string_view name) noexcept {
        if (name == kAuthenticationFailed)
            return BtFailure::AuthenticationFailed;
        if (name == kAuthenticationRejected)
            return BtFailure::AuthenticationRejected;
        if (name == kAuthenticationCanceled)
            return BtFailure::AuthenticationCanceled;
        if (name == kConnectionAttemptFailed)
            return BtFailure::ConnectionAttemptFailed;
        return BtFailure::Failed;
    }

    void handle_signal(const os::connect::DbusIncoming& message) noexcept {
        const std::string_view interface_name = message.header.interface_name();
        const std::string_view member = message.header.member();
        if (interface_name == os::connect::BluezClient::kBusService
            && member == kNameOwnerChanged) {
            apply_name_owner_changed(message);
            return;
        }
        if (interface_name == os::connect::BluezObjects::kObjectManagerInterface) {
            if (member == kInterfacesAdded)
                merge_added(message);
            if (member == kInterfacesRemoved)
                merge_removed(message);
            return;
        }
        if (interface_name == os::connect::BluezObjects::kPropertiesInterface
            && member == kPropertiesChanged) {
            merge_changed(message);
        }
    }

    void apply_name_owner_changed(const os::connect::DbusIncoming& message) noexcept {
        os::connect::DbusReader reader{message.body, false};
        auto name = reader.string();
        auto old_owner = reader.string();
        auto new_owner = reader.string();
        if (!name || !old_owner || !new_owner) {
            counters_.decode_errors.add();
            return;
        }
        if (*name != kBlueZName)
            return;
        if (new_owner->empty()) {
            daemon_down();
            return;
        }
        daemon_up_ = true;
        request_objects();
        (void)track(client().register_agent(), BtOp::RegisterAgent);
    }

    void daemon_down() noexcept {
        daemon_up_ = false;
        agent_registered_ = false;
        discovery_running_ = false;
        inventory_.clear();
        prompts_.reset();
        clear_pair();
        inventory_.set_presence(BtPresence::NoDaemon);
        activity_ = BtActivity::idle();
    }

    void request_objects() noexcept {
        (void)track(client().get_managed_objects(), BtOp::GetManagedObjects);
    }

    void merge_added(const os::connect::DbusIncoming& message) noexcept {
        auto added = os::connect::BluezObjects::from_interfaces_added(message);
        if (!added) {
            counters_.decode_errors.add();
            return;
        }
        inventory_.merge(*added);
        file_batteries(*added);
        if (repair_after_remove_) {
            const os::connect::BtAddr repair = *repair_after_remove_;
            for (const auto& device : added->devices()) {
                if (!(device.path.addr() == repair))
                    continue;
                repair_after_remove_.reset();
                start_pair(repair);
                break;
            }
        }
        update_presence();
        maybe_auto_first();
    }

    void merge_removed(const os::connect::DbusIncoming& message) noexcept {
        auto gone = os::connect::BluezObjects::from_interfaces_removed(message);
        if (!gone) {
            counters_.decode_errors.add();
            return;
        }
        auto device = os::connect::BtDevicePath::parse(gone->path.view());
        if (device && gone->device) {
            inventory_.drop_device(*device);
        } else if (device && gone->battery) {
            if (auto* row = inventory_.find_device(*device))
                row->battery.reset();
        }
        update_presence();
    }

    void merge_changed(const os::connect::DbusIncoming& message) noexcept {
        auto changed = os::connect::BluezObjects::from_properties_changed(message);
        if (!changed) {
            counters_.decode_errors.add();
            return;
        }
        inventory_.merge(*changed);
        file_batteries(*changed);
        update_presence();
    }

    void file_batteries(const os::connect::BluezObjects& objects) noexcept {
        for (const auto& battery : objects.batteries()) {
            if (!battery.percentage)
                continue;
            if (auto* row = inventory_.find_device(battery.path))
                row->battery = battery.percentage;
        }
    }

    void show_authorize(const os::connect::DbusHeader& header, os::connect::BtAddr addr) noexcept {
        show_prompt(
            header,
            infra::make<BtPrompt>(
                BtPrompt::Authorize{prompts_.next_gen(), addr, inventory_.device_kind(addr), {}}
            ),
            true
        );
    }

    void show_pin(
        const os::connect::DbusHeader& header,
        os::connect::BtAddr addr,
        os::connect::PinCode pin
    ) noexcept {
        show_prompt(
            header,
            infra::make<BtPrompt>(BtPrompt::ShowPin{prompts_.next_gen(), addr, pin, {}}),
            false
        );
    }

    void show_passkey(
        os::connect::BtAddr addr,
        os::connect::Passkey passkey,
        os::connect::PasskeyDigits digits
    ) noexcept {
        show_prompt(
            os::connect::DbusHeader{},
            infra::make<BtPrompt>(
                BtPrompt::ShowPasskey{prompts_.next_gen(), passkey, addr, digits, {}}
            ),
            false
        );
    }

    void show_prompt(const os::connect::DbusHeader& header, BtPrompt prompt, bool held) noexcept {
        if (const auto canceled = prompts_.show(prompt, held, header))
            send_reply(*canceled);
    }

    void send_reply(const BtAgent::Reply& reply) noexcept {
        if (!transport_.connected())
            return;
        BtAgent::send(transport_.bus(), reply);
    }

    void accept_call(const os::connect::DbusHeader& header) noexcept {
        BtAgent::Reply reply{};
        reply.header = header;
        reply.act = BtAgent::Reply::Act::Accept;
        send_reply(reply);
    }

    void reject_call(const os::connect::DbusHeader& header) noexcept {
        BtAgent::Reply reply{};
        reply.header = header;
        reply.act = BtAgent::Reply::Act::Reject;
        send_reply(reply);
    }

    void cancel_call(const os::connect::DbusHeader& header) noexcept {
        BtAgent::Reply reply{};
        reply.header = header;
        reply.act = BtAgent::Reply::Act::Cancel;
        send_reply(reply);
    }

    void send_pin(const os::connect::DbusHeader& header, os::connect::PinCode pin) noexcept {
        BtAgent::Reply reply{};
        reply.header = header;
        reply.act = BtAgent::Reply::Act::Pin;
        reply.pin = pin;
        send_reply(reply);
    }

    void send_passkey(
        const os::connect::DbusHeader& header,
        os::connect::Passkey passkey
    ) noexcept {
        BtAgent::Reply reply{};
        reply.header = header;
        reply.act = BtAgent::Reply::Act::Passkey;
        reply.passkey = passkey;
        send_reply(reply);
    }

    void drop_prompt() noexcept {
        if (const auto canceled = prompts_.drop())
            send_reply(*canceled);
    }

    void flush_answer() noexcept {
        if (const auto reply = prompts_.take_answer_reply())
            send_reply(*reply);
    }

    void begin_session() noexcept {
        if (started_)
            return;
        started_ = true;
        (void)track(client().add_object_manager_match(), BtOp::Ignore);
        (void)track(client().add_properties_match(), BtOp::Ignore);
        (void)track(client().watch_daemon(), BtOp::Ignore);
        (void)track(client().name_has_owner(), BtOp::NameHasOwner);
    }

    void service(os::RawMonotonicClock::time_point now) noexcept {
        prompts_.arm(now);
        if (pair_addr_ && !pair_started_)
            pair_started_ = now;
        flush_answer();
        check_deadlines(now);
        if (!transport_.connected())
            return;
        maybe_auto_first();
        issue_intents();
    }

    void check_deadlines(os::RawMonotonicClock::time_point now) noexcept {
        if (prompts_.expired(now, kPromptTimeout))
            drop_prompt();
        if (!pair_addr_ || !pair_started_)
            return;
        if (now - *pair_started_ < kPairTimeout)
            return;
        failure_ = BtFailure::PairTimedOut;
        if (auto path = device_path(*pair_addr_)) {
            (void)track(client().cancel_pairing(*path), BtOp::CancelPairing);
        }
        clear_pair();
    }

    void issue_intents() noexcept {
        if (stop_discovery_go_) {
            stop_discovery_go_ = false;
            stop_discovery();
        }
        if (discovery_wanted_ && pairing_page() && !discovery_running_)
            start_discovery();
        if (cancel_pair_go_) {
            cancel_pair_go_ = false;
            cancel_pair();
        }
        if (pair_go_) {
            const os::connect::BtAddr addr = *pair_go_;
            pair_go_.reset();
            begin_pair(addr);
        }
        if (connect_go_) {
            const os::connect::BtAddr addr = *connect_go_;
            connect_go_.reset();
            begin_connect(addr);
        }
        if (disconnect_go_) {
            const os::connect::BtAddr addr = *disconnect_go_;
            disconnect_go_.reset();
            if (auto path = device_path(addr)) {
                (void)track(client().disconnect_device(*path), BtOp::Disconnect, addr);
            }
        }
        if (remove_go_) {
            const os::connect::BtAddr addr = *remove_go_;
            remove_go_.reset();
            remove_device(addr);
        }
        if (remove_all_go_) {
            remove_all_go_ = false;
            remove_all_active_ = true;
        }
        pump_remove_all();
    }

    [[nodiscard]] bool pairing_page() const noexcept {
        return page_ == BtPageMode::Pairing || page_ == BtPageMode::PairingAll;
    }

    void start_discovery() noexcept {
        if (!pairing_page() || inventory_.presence() != BtPresence::Ready)
            return;
        if (inventory_.adapters_empty() || discovery_running_)
            return;
        const auto adapter = inventory_.primary_adapter().path;
        (void)track(client().apply_discovery_filter(adapter), BtOp::SetFilter);
        (void)track(client().start_discovery(adapter), BtOp::StartDiscovery);
        discovery_running_ = true;
        if (!activity_.busy())
            activity_ = BtActivity::discovering();
    }

    void stop_discovery() noexcept {
        if (!discovery_running_)
            return;
        discovery_running_ = false;
        if (!inventory_.adapters_empty()) {
            (void)track(
                client().stop_discovery(inventory_.primary_adapter().path),
                BtOp::StopDiscovery
            );
        }
        if (!activity_.busy())
            activity_ = BtActivity::idle();
    }

    void cancel_pair() noexcept {
        if (!pair_addr_)
            return;
        if (auto path = device_path(*pair_addr_)) {
            (void)track(client().cancel_pairing(*path), BtOp::CancelPairing);
        }
        clear_pair();
    }

    void begin_pair(os::connect::BtAddr addr) noexcept {
        if (!daemon_up_ || inventory_.presence() != BtPresence::Ready) {
            failure_ = BtFailure::Failed;
            return;
        }
        failure_ = BtFailure::None;
        if (const auto* device = inventory_.find_device(addr);
            device && device->paired && *device->paired) {
            activity_ = BtActivity::pairing(addr);
            pair_addr_ = addr;
            pair_started_.reset();
            repair_after_remove_ = addr;
            (void)track(
                client().remove_device(inventory_.primary_adapter().path, device->path),
                BtOp::RemoveDevice,
                addr
            );
            return;
        }
        start_pair(addr);
    }

    void start_pair(os::connect::BtAddr addr) noexcept {
        auto path = device_path(addr);
        if (!path) {
            failure_ = BtFailure::Failed;
            return;
        }
        activity_ = BtActivity::pairing(addr);
        pair_addr_ = addr;
        pair_started_.reset();
        failure_ = BtFailure::None;
        (void)track(client().pair(*path), BtOp::Pair, addr);
    }

    void begin_connect(os::connect::BtAddr addr) noexcept {
        auto path = device_path(addr);
        if (!path) {
            failure_ = BtFailure::Failed;
            return;
        }
        activity_ = BtActivity::connecting(addr);
        failure_ = BtFailure::None;
        (void)track(client().connect_device(*path), BtOp::Connect, addr);
    }

    void remove_device(os::connect::BtAddr addr) noexcept {
        auto path = device_path(addr);
        if (!path || inventory_.adapters_empty()) {
            failure_ = BtFailure::Failed;
            return;
        }
        (void)track(
            client().remove_device(inventory_.primary_adapter().path, *path),
            BtOp::RemoveDevice,
            addr
        );
    }

    void pump_remove_all() noexcept {
        if (!remove_all_active_ || transport_.pending_in_flight(BtOp::RemoveDevice))
            return;
        for (const auto& device : inventory_.devices()) {
            if (!(device.paired && *device.paired))
                continue;
            if (inventory_.adapters_empty())
                break;
            (void)track(
                client().remove_device(inventory_.primary_adapter().path, device.path),
                BtOp::RemoveDevice,
                device.path.addr()
            );
            return;
        }
        remove_all_active_ = false;
    }

    [[nodiscard]] std::optional<os::connect::BtDevicePath> device_path(
        os::connect::BtAddr addr
    ) const noexcept {
        return inventory_.device_path(addr);
    }

    void update_presence() noexcept { inventory_.update_presence(daemon_up_); }

    void clear_pair() noexcept {
        pair_addr_.reset();
        pair_started_.reset();
        repair_after_remove_.reset();
        if (activity_.busy()) {
            activity_ = discovery_running_ && pairing_page() ? BtActivity::discovering()
                                                             : BtActivity::idle();
        }
    }

    void maybe_auto_first() noexcept {
        if (!auto_first_ || !pairing_page() || activity_.busy())
            return;
        for (const auto& device : inventory_.devices()) {
            if (device.paired && *device.paired)
                continue;
            if (!os::connect::bt_kind_is_input(device.kind.value_or(os::connect::BtKind::Other)))
                continue;
            auto_first_ = false;
            pair_go_ = device.path.addr();
            return;
        }
    }

    void publish() noexcept {
        BtView next;
        next.presence = inventory_.presence();
        next.activity = activity_;
        next.failure = failure_;
        if (!inventory_.adapters_empty()) {
            const auto& adapter = inventory_.primary_adapter();
            next.adapter_name = adapter.alias;
            next.adapter_addr = adapter.address;
            next.powered = adapter.powered.value_or(false);
        }
        if (!same_view(next, view_)) {
            next.gen = view_.gen.next();
            view_ = next;
        }
        publish_devices();
        publish_prompt();
    }

    [[nodiscard]] static bool same_view(const BtView& a, const BtView& b) noexcept {
        return a.presence == b.presence
            && a.activity == b.activity
            && a.failure == b.failure
            && a.adapter_name == b.adapter_name
            && a.adapter_addr == b.adapter_addr
            && a.powered == b.powered;
    }

    [[nodiscard]] bool visible(const os::connect::BluezObjectsDevice& device) const noexcept {
        const bool paired = device.paired && *device.paired;
        switch (page_) {
            case BtPageMode::Paired:
                return paired;
            case BtPageMode::Pairing:
                return os::connect::bt_kind_is_input(
                    device.kind.value_or(os::connect::BtKind::Other)
                );
            case BtPageMode::PairingAll:
                return true;
            case BtPageMode::Closed:
                return false;
        }
        return false;
    }

    void publish_devices() noexcept {
        std::array<std::optional<BtDeviceViewRow>, BtDeviceView::kRows> rows{};
        std::size_t used = 0;
        for (const auto& device : inventory_.devices()) {
            if (used >= rows.size())
                break;
            if (!visible(device))
                continue;
            BtDeviceViewRow row;
            row.addr = device.path.addr();
            if (device.alias)
                row.name = *device.alias;
            row.kind = device.kind.value_or(os::connect::BtKind::Other);
            row.paired = device.paired && *device.paired;
            row.trusted = device.trusted && *device.trusted;
            row.connected = device.connected && *device.connected;
            row.rssi = device.rssi;
            row.battery = device.battery;
            rows[used].emplace(row);
            ++used;
        }
        if (rows == device_view_.rows)
            return;
        device_view_.rows = rows;
        device_view_.gen = device_view_.gen.next();
    }

    void publish_prompt() noexcept {
        std::optional<BtPrompt> next = prompts_.view();
        if (next == prompt_view_.prompt)
            return;
        prompt_view_.prompt = next;
        prompt_view_.gen = prompt_view_.gen.next();
    }

    BtTransport<Bus> transport_;
    Radio radio_;
    BtInventory inventory_;
    BtPromptSession prompts_;
    BtCounters counters_;

    BtView view_{};
    BtDeviceView device_view_{};
    BtPromptView prompt_view_{};

    BtActivity activity_{};
    BtFailure failure_ = BtFailure::None;
    BtPageMode page_ = BtPageMode::Closed;
    bool auto_first_ = false;

    bool started_ = false;
    bool daemon_up_ = false;
    bool agent_registered_ = false;
    bool discovery_running_ = false;

    std::optional<os::connect::BtAddr> pair_go_{};
    std::optional<os::connect::BtAddr> connect_go_{};
    std::optional<os::connect::BtAddr> disconnect_go_{};
    std::optional<os::connect::BtAddr> remove_go_{};
    bool cancel_pair_go_ = false;
    bool reset_adapter_go_ = false;
    bool boot_spent_ = false;
    std::optional<os::Deadline> boot_due_{};
    bool remove_all_go_ = false;
    bool remove_all_active_ = false;
    bool discovery_wanted_ = false;
    bool stop_discovery_go_ = false;

    std::optional<os::connect::BtAddr> pair_addr_{};
    std::optional<os::RawMonotonicClock::time_point> pair_started_{};
    std::optional<os::connect::BtAddr> repair_after_remove_{};

    struct AskSink {
        BasicBtService& self;
        os::connect::DbusHeader header;
        using Head = os::connect::AgentAsk::Head;

        void on(const os::connect::AgentAsk::Release&, const Head&) noexcept {
            self.accept_call(header);
        }

        void on(const os::connect::AgentAsk::Cancel&, const Head&) noexcept {
            self.drop_prompt();
            self.accept_call(header);
        }

        void on(const os::connect::AgentAsk::AuthorizeService& ask, const Head&) noexcept {
            const os::connect::BtAddr addr = ask.device.addr();
            const bool in_session = self.pairing_page();
            const bool pairing_this = self.activity_.device() == addr;
            if ((in_session && pairing_this) || self.inventory_.trusted(addr)) {
                self.accept_call(header);
                return;
            }
            if (!in_session) {
                self.reject_call(header);
                return;
            }
            self.show_authorize(header, addr);
        }

        void on(const os::connect::AgentAsk::RequestAuthorization& ask, const Head&) noexcept {
            const os::connect::BtAddr addr = ask.device.addr();
            const bool in_session = self.pairing_page();
            if (!in_session) {
                self.reject_call(header);
                return;
            }
            if (self.activity_.device() == addr) {
                self.accept_call(header);
                return;
            }
            self.show_authorize(header, addr);
        }

        void on(const os::connect::AgentAsk::RequestPinCode& ask, const Head&) noexcept {
            const os::connect::BtAddr addr = ask.device.addr();
            if (!self.pairing_page()) {
                self.reject_call(header);
                return;
            }
            if (self.inventory_.device_kind(addr) == os::connect::BtKind::Keyboard) {
                const os::connect::PinCode pin = self.prompts_.fresh_pin();
                self.show_pin(header, addr, pin);
                self.send_pin(header, pin);
                return;
            }
            self.send_pin(header, BtAgent::default_pin());
        }

        void on(const os::connect::AgentAsk::DisplayPinCode& ask, const Head&) noexcept {
            if (!self.pairing_page()) {
                self.reject_call(header);
                return;
            }
            self.show_pin(header, ask.device.addr(), ask.pin);
            self.accept_call(header);
        }

        void on(const os::connect::AgentAsk::DisplayPasskey& ask, const Head&) noexcept {
            if (!self.pairing_page()) {
                self.reject_call(header);
                return;
            }
            self.show_passkey(ask.device.addr(), ask.passkey, ask.digits);
            self.accept_call(header);
        }

        void on(const os::connect::AgentAsk::RequestPasskey& ask, const Head&) noexcept {
            if (!self.pairing_page()) {
                self.reject_call(header);
                return;
            }
            self.show_prompt(
                header,
                infra::make<BtPrompt>(
                    BtPrompt::EnterPasskey{self.prompts_.next_gen(), ask.device.addr(), {}}
                ),
                true
            );
        }

        void on(const os::connect::AgentAsk::RequestConfirmation& ask, const Head&) noexcept {
            if (!self.pairing_page()) {
                self.reject_call(header);
                return;
            }
            self.show_prompt(
                header,
                infra::make<BtPrompt>(
                    BtPrompt::Confirm{self.prompts_.next_gen(), ask.passkey, ask.device.addr(), {}}
                ),
                true
            );
        }

        void misrouted(const os::connect::AgentAsk&) noexcept {}
    };

    void handle_call(const os::connect::DbusIncoming& message) noexcept {
        auto ask = os::connect::BluezAgent::handle(transport_.bus(), message);
        if (!ask) {
            counters_.agent_errors.add();
            return;
        }
        if (!ask->has_value())
            return;
        AskSink sink{*this, message.header};
        infra::dispatch<infra::AllRouted>(**ask, sink);
    }
};

}
