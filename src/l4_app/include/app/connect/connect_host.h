// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>

#include "app/connect/connect_channel.h"
#include "app/connect/view_mark.h"
#include "app/connect/connect_fd_sync.h"
#include "app/connect/connect_sink.h"
#include "app/input/bt_idle_cell.h"
#include "infra/message_sum.h"
#include "infra/opt_ref.h"
#include "infra/park_timeout.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "os/clock.h"
#include "svc/types.h"
#include "os/epoll_set.h"
#include "svc/connect/connect_fd_delta.h"
#include "svc/connect/view_gen.h"
#include "svc/connect/wifi_link.h"

namespace mister::app::connect {

template <class Wifi, class Bt, class Net>
class BasicConnectHost {
    TASTY_SEAT_RESIDENT(Connect);

public:
    static constexpr infra::ParkTimeout kEngagedPark{250};
    static constexpr infra::ParkTimeout kIdlePark{2000};

    static constexpr std::size_t kBatch = ConnectChannel::kRequestDepth;

    struct Wiring {
        ConnectChannel::Server server;
        const os::IClock& clock;

        infra::OptRef<const input::BtIdleCell> bt_idle{};
    };

    BasicConnectHost(os::EpollSet epoll, Wifi wifi, Bt bt, Wiring w, Net net = Net{}) noexcept
        : epoll_(std::move(epoll)),
          wifi_(std::move(wifi)),
          bt_(std::move(bt)),
          net_(std::move(net)),
          server_(std::move(w.server)),
          clock_(w.clock),
          sync_(epoll_),
          sink_(wifi_, bt_, net_),
          bt_idle_(w.bt_idle) {}

    BasicConnectHost(const BasicConnectHost&) = delete;
    BasicConnectHost& operator=(const BasicConnectHost&) = delete;

    [[nodiscard]] const os::EpollSet& epoll() const noexcept { return epoll_; }

    void serve() noexcept {
        const os::RawMonotonicClock::time_point now = clock_.now();
        bool routed = false;
        for (std::size_t n = 0; n < kBatch; ++n) {
            const std::optional<svc::connect::ConnectRequest> request = server_.pop();
            if (!request)
                break;
            infra::dispatch<infra::AllRouted>(*request, sink_);
            requests_.add();
            routed = true;
        }
        take_bt_idle_(routed);
        sync_.apply(wifi_.tick(now), wifi_);
        sync_.apply(bt_.tick(now), bt_);
        sync_.apply(net_.tick(now), net_);
        publish_();
    }

    void stop() noexcept { bt_.stop(); }

    [[nodiscard]] bool idle() const noexcept { return server_.requests_empty(); }

    [[nodiscard]] infra::ParkTimeout park_ms() const noexcept {
        return engaged_() ? kEngagedPark : kIdlePark;
    }

    [[nodiscard]] infra::Tally requests() const noexcept { return requests_; }

    [[nodiscard]] infra::Tally fd_add_failures() const noexcept { return sync_.add_failures(); }

    [[nodiscard]] infra::Tally misrouted() const noexcept { return sink_.misrouted_count(); }

    [[nodiscard]] infra::Tally bt_idle_disconnects() const noexcept { return bt_idle_sent_; }

    [[nodiscard]] infra::Tally bt_idle_refused() const noexcept { return bt_idle_refused_; }

    [[nodiscard]] const Wifi& wifi() const noexcept { return wifi_; }

    [[nodiscard]] const Bt& bt() const noexcept { return bt_; }

    [[nodiscard]] const Net& net() const noexcept { return net_; }

private:
    [[nodiscard]] bool engaged_() const noexcept {
        return sink_.wifi_page_open()
            || sink_.bt_page_open()
            || net_.engaged()
            || wifi_.view().link == svc::connect::WifiLink::Associating
            || wifi_.view().link == svc::connect::WifiLink::Handshake
            || bt_.view().activity.busy()
            || bt_idle_pending_();
    }

    [[nodiscard]] bool bt_idle_pending_() const noexcept {
        return bt_idle_ask_.addrs.front().has_value();
    }

    void take_bt_idle_(bool routed) noexcept {
        if (bt_idle_) {
            if (const std::optional<input::BtIdleAsk> ask = bt_idle_reader_.take_if_changed(
                    *bt_idle_
                )) {
                for (const std::optional<os::connect::BtAddr>& unsent : bt_idle_ask_.addrs) {
                    if (unsent)
                        bt_idle_refused_.add();
                }
                bt_idle_ask_ = *ask;
            }
        }

        if (routed || !bt_idle_pending_() || bt_.disconnect_pending())
            return;
        const os::connect::BtAddr addr = *bt_idle_ask_.addrs.front();
        std::shift_left(bt_idle_ask_.addrs.begin(), bt_idle_ask_.addrs.end(), 1);
        bt_idle_ask_.addrs.back().reset();
        sink_.on(svc::connect::ConnectRequest::BtDisconnect{addr});
        bt_idle_sent_.add();
    }

    template <class View>
    void publish_view_(const View& view, ViewMark& mark) noexcept {
        if (mark.take(view.gen))
            server_.publish(view);
    }

    void publish_() noexcept {
        publish_view_(wifi_.view(), wifi_gen_);
        publish_view_(wifi_.scan_view(), scan_gen_);
        publish_view_(wifi_.saved_view(), saved_gen_);
        publish_view_(bt_.view(), bt_gen_);
        publish_view_(bt_.device_view(), devices_gen_);
        publish_view_(bt_.prompt_view(), prompt_gen_);
        publish_view_(net_.view(), net_gen_);
    }

    os::EpollSet epoll_;
    Wifi wifi_;
    Bt bt_;
    Net net_;
    ConnectChannel::Server server_;
    const os::IClock& clock_;
    ConnectFdSync sync_;
    BasicConnectSink<Wifi, Bt, Net> sink_;
    ViewMark wifi_gen_;
    ViewMark scan_gen_;
    ViewMark saved_gen_;
    ViewMark bt_gen_;
    ViewMark devices_gen_;
    ViewMark prompt_gen_;
    ViewMark net_gen_;
    infra::Tally requests_{};
    infra::OptRef<const input::BtIdleCell> bt_idle_;
    input::BtIdleCell::Reader bt_idle_reader_{};
    input::BtIdleAsk bt_idle_ask_{};
    infra::Tally bt_idle_sent_{};
    infra::Tally bt_idle_refused_{};
};

}
