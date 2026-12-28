// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>

#include "app/connect/connect_cells.h"
#include "infra/xthread/inbox.h"
#include "infra/mint_guard.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/park_wake.h"
#include "svc/connect/connect_request.h"

namespace mister::app::connect {

class ConnectChannel {
    TASTY_SEAT_MEDIATOR(Ui, Connect);

    struct Cells {
        WifiViewCell wifi{};
        WifiScanViewCell scan{};
        WifiSavedViewCell saved{};
        BtViewCell bt{};
        BtDeviceViewCell devices{};
        BtPromptViewCell prompt{};
        NetViewCell net{};
    };

public:
    static constexpr std::size_t kRequestDepth = 8;
    using Requests = xthread::Inbox<
        svc::connect::ConnectRequest,
        kRequestDepth,
        xthread::EventFdKick,
        SeatTag::Ui,
        SeatTag::Connect>;

    class Sender {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        Sender() noexcept = default;

        [[nodiscard]] explicit operator bool() const noexcept { return requests_.has_value(); }

        [[nodiscard]] bool send(const svc::connect::ConnectRequest& request) noexcept {
            return requests_.has_value() && requests_->push(request);
        }

    private:
        friend class ConnectChannel;

        explicit Sender(Requests& requests) noexcept : requests_(requests) {}

        infra::OptRef<Requests> requests_{};
    };

    class Viewer {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        Viewer() noexcept = default;

        [[nodiscard]] explicit operator bool() const noexcept { return cells_.has_value(); }

        [[nodiscard]] std::optional<svc::connect::WifiView> take_wifi() noexcept {
            return cells_.has_value() ? wifi_.take_if_changed(cells_->wifi) : std::nullopt;
        }

        [[nodiscard]] std::optional<svc::connect::WifiScanView> take_scan() noexcept {
            return cells_.has_value() ? scan_.take_if_changed(cells_->scan) : std::nullopt;
        }

        [[nodiscard]] std::optional<svc::connect::WifiSavedView> take_saved() noexcept {
            return cells_.has_value() ? saved_.take_if_changed(cells_->saved) : std::nullopt;
        }

        [[nodiscard]] std::optional<svc::connect::BtView> take_bt() noexcept {
            return cells_.has_value() ? bt_.take_if_changed(cells_->bt) : std::nullopt;
        }

        [[nodiscard]] std::optional<svc::connect::BtDeviceView> take_devices() noexcept {
            return cells_.has_value() ? devices_.take_if_changed(cells_->devices) : std::nullopt;
        }

        [[nodiscard]] std::optional<svc::connect::BtPromptView> take_prompt() noexcept {
            return cells_.has_value() ? prompt_.take_if_changed(cells_->prompt) : std::nullopt;
        }

        [[nodiscard]] std::optional<svc::connect::NetView> take_net() noexcept {
            return cells_.has_value() ? net_.take_if_changed(cells_->net) : std::nullopt;
        }

        [[nodiscard]] bool pending() const noexcept {
            return cells_.has_value()
                && (wifi_.unread(cells_->wifi)
                    || scan_.unread(cells_->scan)
                    || saved_.unread(cells_->saved)
                    || bt_.unread(cells_->bt)
                    || devices_.unread(cells_->devices)
                    || prompt_.unread(cells_->prompt)
                    || net_.unread(cells_->net));
        }

    private:
        friend class ConnectChannel;

        explicit Viewer(const Cells& cells) noexcept : cells_(cells) {}

        infra::OptRef<const Cells> cells_{};
        WifiViewCell::Reader wifi_{};
        WifiScanViewCell::Reader scan_{};
        WifiSavedViewCell::Reader saved_{};
        BtViewCell::Reader bt_{};
        BtDeviceViewCell::Reader devices_{};
        BtPromptViewCell::Reader prompt_{};
        NetViewCell::Reader net_{};
    };

    class Server {
        TASTY_SEAT_RESIDENT(Connect);

    public:
        Server() noexcept = default;

        [[nodiscard]] explicit operator bool() const noexcept { return requests_.has_value(); }

        [[nodiscard]] std::optional<svc::connect::ConnectRequest> pop() noexcept {
            return requests_.has_value() ? requests_->pop() : std::nullopt;
        }

        [[nodiscard]] bool requests_empty() const noexcept {
            return !requests_.has_value() || requests_->empty();
        }

        void publish(const svc::connect::WifiView& v) noexcept {
            if (cells_.has_value())
                cells_->wifi.publish(v);
        }

        void publish(const svc::connect::WifiScanView& v) noexcept {
            if (cells_.has_value())
                cells_->scan.publish(v);
        }

        void publish(const svc::connect::WifiSavedView& v) noexcept {
            if (cells_.has_value())
                cells_->saved.publish(v);
        }

        void publish(const svc::connect::BtView& v) noexcept {
            if (cells_.has_value())
                cells_->bt.publish(v);
        }

        void publish(const svc::connect::BtDeviceView& v) noexcept {
            if (cells_.has_value())
                cells_->devices.publish(v);
        }

        void publish(const svc::connect::BtPromptView& v) noexcept {
            if (cells_.has_value())
                cells_->prompt.publish(v);
        }

        void publish(const svc::connect::NetView& v) noexcept {
            if (cells_.has_value())
                cells_->net.publish(v);
        }

    private:
        friend class ConnectChannel;

        Server(Requests& requests, Cells& cells) noexcept : requests_(requests), cells_(cells) {}

        infra::OptRef<Requests> requests_{};
        infra::OptRef<Cells> cells_{};
    };

    explicit ConnectChannel(xthread::WakeRef<SeatTag::Connect> connect_wake) noexcept
        : requests_(connect_wake) {}

    ConnectChannel(const ConnectChannel&) = delete;
    ConnectChannel& operator=(const ConnectChannel&) = delete;

    [[nodiscard]] Sender sender() noexcept {
        return minted_.mint(infra::MintGuard::End::first) ? Sender{requests_} : Sender{};
    }

    [[nodiscard]] Viewer viewer() noexcept {
        return minted_.mint(infra::MintGuard::End::second) ? Viewer{cells_} : Viewer{};
    }

    [[nodiscard]] Server server() noexcept {
        return minted_.mint(infra::MintGuard::End::third) ? Server{requests_, cells_} : Server{};
    }

private:
    Requests requests_;
    Cells cells_{};
    infra::MintGuard minted_{};
};

}
