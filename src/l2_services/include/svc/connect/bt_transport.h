// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "os/connect/bluez_client.h"
#include "os/connect/bt_addr.h"
#include "os/connect/dbus_incoming.h"
#include "os/connect/dbus_message.h"
#include "os/connect/dbus_serial.h"
#include "svc/connect/bt_counters.h"

namespace mister::svc::connect {

struct BusRetireDepth {
    std::uint8_t v = 0;

    [[nodiscard]] constexpr std::size_t size() const noexcept {
        const std::size_t places = v;
        return places;
    }

    friend constexpr bool operator==(BusRetireDepth, BusRetireDepth) = default;
};

inline constexpr BusRetireDepth kRetiringBuses{4};

struct TrackedCallDepth {
    std::uint8_t v = 0;

    [[nodiscard]] constexpr std::size_t size() const noexcept {
        const std::size_t places = v;
        return places;
    }

    friend constexpr bool operator==(TrackedCallDepth, TrackedCallDepth) = default;
};

inline constexpr TrackedCallDepth kTrackedCalls{12};

enum class BtOp : std::uint8_t {
    Ignore,
    NameHasOwner,
    GetManagedObjects,
    RegisterAgent,
    RequestDefaultAgent,
    UnregisterAgent,
    Pair,
    Trusted,
    Connect,
    Disconnect,
    RemoveDevice,
    CancelPairing,
    StartDiscovery,
    StopDiscovery,
    SetFilter,
    kCount,
};

template <class B>
concept BtBus = requires(
    B& bus,
    const B& const_bus,
    std::string_view path,
    const os::connect::DbusMessage& message,
    const os::connect::DbusIncoming& incoming
) {
    { B::kSystemBusSocket } -> std::convertible_to<std::string_view>;
    { B::open(path) } -> std::same_as<Ex<std::optional<B>>>;
    { const_bus.fd() } -> std::same_as<const UniqueFd*>;
    { bus.ready() } -> std::same_as<bool>;
    { bus.closed() } -> std::same_as<bool>;
    { bus.poll() } -> std::same_as<Ex<std::optional<os::connect::DbusIncoming>>>;
    { bus.call(message) } -> std::same_as<Ex<os::connect::DbusSerial>>;
    { bus.reply(incoming, message) } -> std::same_as<Ex<void>>;
    requires requires(B& b) { os::connect::BluezClient{b}; };
};

template <class Bus>
class BtTransport {
    TASTY_SEAT_EXEMPT(component);

public:
    struct Pending {
        os::connect::DbusSerial serial{};
        BtOp op = BtOp::Ignore;
        os::connect::BtAddr addr{};
    };

    explicit BtTransport(std::string socket_path) noexcept : socket_path_(std::move(socket_path)) {}

    [[nodiscard]] bool connected() const noexcept { return bus_.has_value(); }

    [[nodiscard]] Bus& bus() noexcept { return *bus_; }

    [[nodiscard]] bool retiring_full() const noexcept {
        for (const auto& slot : retiring_buses_)
            if (!slot)
                return false;
        return true;
    }

    [[nodiscard]] bool open(BtCounters& counters) noexcept {
        auto opened = Bus::open(socket_path_);
        if (!opened) {
            counters.open_errors.add();
            return false;
        }
        if (!opened->has_value())
            return false;
        bus_.emplace(std::move(**opened));
        return true;
    }

    [[nodiscard]] bool retire(BtCounters& counters) noexcept {
        if (!bus_)
            return false;
        for (auto& slot : retiring_buses_) {
            if (slot)
                continue;
            slot.emplace(std::move(*bus_));
            bus_.reset();
            return true;
        }
        counters.retire_refusals.add();
        return false;
    }

    void drop_retired() noexcept {
        for (auto& slot : retiring_buses_)
            slot.reset();
    }

    void close() noexcept { bus_.reset(); }

    void clear_pending() noexcept { pending_ = {}; }

    void track(
        Ex<os::connect::DbusSerial> serial,
        BtOp op,
        os::connect::BtAddr addr,
        BtCounters& counters
    ) noexcept {
        if (!serial) {
            counters.send_errors.add();
            return;
        }
        for (auto& slot : pending_) {
            if (slot)
                continue;
            slot = Pending{*serial, op, addr};
            return;
        }
        counters.send_errors.add();
    }

    [[nodiscard]] std::optional<Pending> take_pending(os::connect::DbusSerial serial) noexcept {
        for (auto& slot : pending_) {
            if (!slot || !(slot->serial == serial))
                continue;
            const Pending pending = *slot;
            slot.reset();
            return pending;
        }
        return std::nullopt;
    }

    [[nodiscard]] bool pending_in_flight(BtOp op) const noexcept {
        for (const auto& slot : pending_)
            if (slot && slot->op == op)
                return true;
        return false;
    }

private:
    std::string socket_path_;
    std::optional<Bus> bus_;
    std::array<std::optional<Bus>, kRetiringBuses.size()> retiring_buses_{};
    std::array<std::optional<Pending>, kTrackedCalls.size()> pending_{};
};

}
