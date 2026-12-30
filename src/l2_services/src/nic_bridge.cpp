// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/nic_bridge.h"

#include "infra/message_sum.h"
#include "svc/nic_control_dispatch.h"
#include "svc/nic_link_plan.h"

namespace mister::svc {

static_assert(NicControlSink<NicBridge>);

NicBridge::NicBridge(const Wiring& w) noexcept
    : inbox_(w.inbox),
      window_(w.window),
      port_(w.port),
      cell_(w.status),
      setup_cell_(w.setup),
      clock_(w.clock),
      row_(w.row) {}

NicBridge::~NicBridge() = default;

void NicBridge::serve() noexcept {
    TASTY_SEAT_BODY(NicBridge);
    bool changed = false;
    while (const auto m = inbox_.pop()) {
        infra::dispatch<NicControlRoutes>(*m, *this);
        changed = true;
    }
    if (card_) {
        status_.totals = card_->poll().after(status_.totals);
        changed = true;
    }
    if (changed)
        publish_();
}

void NicBridge::on(const NicControl::Start& s) noexcept {
    TASTY_SEAT_BODY(NicBridge);

    if (card_) {
        card_->reset();
        return;
    }
    if (s.make == nullptr)
        return;
    const bool wanted = s.link != NicLink::Off;

    if (!s.window && !row_.owner) {
        if (wanted)
            status_.refused_unproven.add();
        tell_(s, NicRefusal::Unproven);
        return;
    }

    if (setup_reader_.unread(setup_cell_) && !setup_reader_.take_if_changed(setup_cell_, setup_)) {
        setup_.rom_bytes = {};
        return;
    }
    const bool carried = wanted && port_.supports(s.link);
    if (wanted && !carried)
        status_.refused_link.add();
    if (auto opened = window_.open(s.window); !opened) {
        status_.start_failures.add();
        tell_(s, carried ? NicRefusal::Start : NicRefusal::Link);
        return;
    }
    card_ = s.make(
        NicGrant{
            .window = window_.window(),
            .port = port_,
            .link = carried ? s.link : NicLink::Off,
            .setup = setup_,
            .clock = clock_
        }
    );

    if (card_ && !carried) {
        card_->rest();
        card_.reset();
        window_.close();
        tell_(s, NicRefusal::Link);
        return;
    }
    if (!card_ || !card_->start()) {
        if (card_)
            card_->stop();
        card_.reset();
        window_.close();
        status_.start_failures.add();
        tell_(s, carried ? NicRefusal::Start : NicRefusal::Link);
        return;
    }
    status_.link = s.link;
    status_.up = true;
    if (card_->waiting_for_link())
        tell_(s, NicRefusal::Link);
}

void NicBridge::on(const NicControl::Stop&) noexcept {
    TASTY_SEAT_BODY(NicBridge);
    stop_card();
}

void NicBridge::misrouted(const NicControl&) noexcept {
    TASTY_SEAT_BODY(NicBridge);
    fatal(Error{Errc::contract, ERR_SITE(), 0}, "NicControl misrouted");
}

void NicBridge::abandon() noexcept {
    TASTY_SEAT_BODY(NicBridge);
    while (inbox_.pop()) {
    }
    stop_card();
}

void NicBridge::stop_card() noexcept {
    TASTY_SEAT_BODY(NicBridge);
    if (!card_)
        return;
    card_->stop();
    card_.reset();
    window_.close();
    status_.link = NicLink::Off;
    status_.up = false;
    publish_();
}

void NicBridge::tell_(const NicControl::Start& s, NicRefusal why) noexcept {
    TASTY_SEAT_BODY(NicBridge);
    if (!s.picked || s.link == NicLink::Off)
        return;
    status_.refusal = why;
    status_.picks_refused.add();
}

void NicBridge::publish_() noexcept {
    cell_.publish(status_);
}

}
