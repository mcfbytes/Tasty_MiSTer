// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/minimig/a2065_nic.h"

#include "cores/minimig/a2065_mac.h"
#include "cores/minimig/lance_bits.h"

namespace mister::cores::minimig {

namespace {
using Csr0 = LanceBits::Csr0;
}

A2065Nic::A2065Nic(const svc::NicGrant& grant) noexcept
    : window_(grant.window),
      port_(grant.port),
      plan_(svc::NicLinkPlan::of(grant.link)),
      commands_(window_),
      regs_(window_),
      rings_(window_, port_) {}

Ex<void> A2065Nic::start() {
    TASTY_SEAT_BODY(A2065Nic);
    if (!plan_)
        return std::unexpected(Error{Errc::contract, ERR_SITE(), 0});
    const svc::NicLinkPlan& plan = *plan_;
    commands_.resync();
    power_on_();

    std::optional<svc::MacAddress> carried;
    if (plan.delivery == svc::NicLinkPlan::Delivery::Direct) {
        if (const auto own = port_.iface_mac(plan.iface))
            carried = A2065Mac::from(*own);
    } else if (plan.delivery == svc::NicLinkPlan::Delivery::Macvlan) {
        if (const auto parent = port_.iface_mac(plan.parent))
            carried = A2065Mac::from(*parent);
    }
    port_.prepare(plan, carried);
    offline_ = !port_.open(plan).has_value();

    const A2065Mac mac = A2065Mac::resolve(
        port_.host_mac(),
        port_.iface_mac(svc::NicLinkPlan::kOnboard),
        port_.host_seed()
    );
    munge_.set(mac);
    regs_.set_station(mac.station);
    if (plan.shared()) {
        port_.filter(munge_.wire());
        prom_active_ = false;
    }
    window_.store_station(regs_.station());
    push_shadow_();
    return {};
}

void A2065Nic::reset() noexcept {
    TASTY_SEAT_BODY(A2065Nic);
    commands_.resync();
    power_on_();
    push_shadow_();
}

svc::NicPoll A2065Nic::poll() noexcept {
    TASTY_SEAT_BODY(A2065Nic);
    svc::NicPoll pass{};
    sent_this_pass_ = infra::Tally{};
    const A2065CommandRing::Pending owed = commands_.pending();
    if (owed.overran)
        pass.overruns.add();
    if (owed.restarted) {
        pass.restarts.add();
        power_on_();
        push_shadow_();
    }
    if (owed.entries != A2065CommandCount{}) {
        for (A2065CommandCount n{}; n < owed.entries; n += A2065CommandCount{1}) {
            const A2065CommandSeq at = commands_.read_index();
            const A2065Command c = commands_.take();
            regs_.select(c.rap());
            follow_(regs_.write(c.data(), at));
        }
        pass.commands.add(owed.entries.tally());
        push_shadow_();
        follow_promiscuous_();
    }
    raise_late_receive_();
    pass.frames_in.add(drain_rx_());

    if (regs_.initialised() && rings_.tx_ready(regs_))
        transmit_queued_();
    pass.frames_out = sent_this_pass_;
    return pass;
}

void A2065Nic::stop() noexcept {
    TASTY_SEAT_BODY(A2065Nic);
    window_.store_interrupt({});
    port_.close();
}

void A2065Nic::rest() noexcept {
    TASTY_SEAT_BODY(A2065Nic);
    window_.store_shadow({});
    window_.store_interrupt({});
}

void A2065Nic::power_on_() noexcept {
    window_.store_shadow({});
    window_.store_interrupt({});
    regs_.reset();
}

void A2065Nic::follow_promiscuous_() noexcept {
    if (!plan_ || !plan_->shared())
        return;
    const bool want = regs_.promiscuous();
    if (want == prom_active_)
        return;

    port_.filter(want ? std::nullopt : std::optional<svc::MacAddress>{munge_.wire()});
    prom_active_ = want;
}

void A2065Nic::raise_late_receive_() noexcept {
    const LanceWord held = regs_.csr0().masked(Csr0::kRxon.with(Csr0::kRint));
    if (held != Csr0::kRxon || !rings_.rx_unserviced(regs_))
        return;
    regs_.raise(Csr0::kRint);
    (void)regs_.rethink();
    push_shadow_();
}

infra::Tally A2065Nic::drain_rx_() noexcept {
    if (!rings_.rx_has_space(regs_))
        return infra::Tally{};

    const bool loop = regs_.loopback();
    infra::Tally taken{};
    A2065Line line = line_(A2065Line::Post::Held);
    while (taken != kRxBatch && (loop || rings_.rx_has_space(regs_))) {
        const std::span<std::byte> got = port_.receive(frame_.receive_area());
        if (got.empty())
            break;
        frame_.received(infra::ByteCount{got.size()});
        if (!loop)
            rings_.receive(regs_, munge_, frame_.view(), line);
        taken.add();
    }
    if (taken != infra::Tally{})
        push_shadow_();
    return taken;
}

A2065Line A2065Nic::line_(A2065Line::Post post) const noexcept {
    return A2065Line{window_, commands_.read_index(), post};
}

void A2065Nic::push_shadow_() noexcept {
    line_().push(regs_);
}

void A2065Nic::follow_(const LanceRegisters::Edges& asked) noexcept {
    if (asked.initialised) {
        rings_.reset_loopback_count();
        munge_.set_station(regs_.station());
    }
    bool raised = asked.line;
    if (asked.demand) {
        transmit_queued_();
        raised = regs_.finish_demand();
    }
    if (raised)
        push_shadow_();
}

void A2065Nic::transmit_queued_() noexcept {
    A2065Line line = line_();
    for (infra::Tally walks{}; walks != kTxBatch; walks.add()) {
        const LanceRings::Walk did = rings_.transmit(regs_, munge_, line);
        if (did == LanceRings::Walk::Idle)
            break;
        if (did == LanceRings::Walk::Sent)
            sent_this_pass_.add();
    }
    line.push(regs_);
}

std::unique_ptr<svc::INicPersonality> make_a2065_nic(const svc::NicGrant& grant) {
    return std::make_unique<A2065Nic>(grant);
}

}
