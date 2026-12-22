// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/core_tenancy.h"

#include "infra/prelude.h"

namespace mister::app {

CoreTenancy::CoreTenancy(const Wiring& g) noexcept
    : bay_(g.bay),
      releases_(g.releases),
      advise_site_(g.advise_site),
      clock_(g.clock),
      log_lane_(g.log_lane.producer()),
      storage_life_(g.storage_life),
      mailbox_(g.mailbox),
      disks_(g.disks),
      discs_(g.discs) {}

proto::BlockSlotMask CoreTenancy::poisoned_slots() const noexcept {
    proto::BlockSlotMask m{};
    for (const Retiree& a : abandoned_)
        m = m.united(a.mask);
    return m;
}

Ex<void> CoreTenancy::adopt(const proto::LinkOp::AdoptCore& a, const TenancyCtx& cx) {
    TASTY_SEAT_BODY(CoreTenancy);
    using Built = proto::LinkOp::Built;

    if (drop_owed_)
        settle_retire(RetireEnd::Adopt, cx);
    mailbox_.forget();
    switch (a.outcome) {
        case Built::Core:
            break;
        case Built::NoName:
            return {};
        case Built::NoStorage:

            cx.machine.close(
                Event::ConfStrOnlySession{.cause = Event::ConfStrOnlyCause::NoStorage},
                ERR_SITE()
            );
            return {};
        case Built::RegistryMiss:
            cx.machine.close(
                Event::ConfStrOnlySession{.cause = Event::ConfStrOnlyCause::RegistryMiss},
                ERR_SITE()
            );
            return {};
        case Built::Refused:
            return std::unexpected(Error{a.err, ERR_SITE(), 0});
    }

    const proto::CoreBaySlot slot = a.slot;

    const std::optional<xthread::PoolSlot> at = bay_.slot_of(slot);
    if (!at || bay_.at(*at).gen != a.gen || !bay_.at(*at).core) {
        tally_.stale_adopts.add();
        release_(slot, a.gen);
        return std::unexpected(slot.refusal(Errc::negotiation, ERR_SITE()));
    }

    if (current_) {

        if (slot != adopted_slot_)
            release_(slot, a.gen);
        return std::unexpected(Error{Errc::core_load, ERR_SITE(), 1});
    }
    BuiltCore& built = bay_.at(*at);
    current_ = infra::OptRef<cores::Core>{*built.core};
    adopted_slot_ = slot;
    adopted_gen_ = a.gen;

    if (disks_)
        (void)disks_->attach(built.disk_servants, infra::OptRef{built.disk_words});

    if (built.fed_ring.has_value())
        (void)cx.binder.adopt_fed_ring(std::move(*built.fed_ring), built.pcm_source);
    const cores::CoreAdopt adopting{
        .session = cx.session,
        .declares_turbo = cx.bindings.declares_turbo()
    };
    if (auto r = current_->adopt(adopting); !r) {
        cx.binder.release_feeder();
        drop_borrow_(cx);
        return r;
    }
    return {};
}

void CoreTenancy::drop(LogInstant t0, proto::BlockSlotMask channel_borrows, const TenancyCtx& cx) {
    TASTY_SEAT_BODY(CoreTenancy);
    if (current_.has_value()) {

        if (auto r = current_->shutdown(); !r) {
            cx.machine.advise(Event::SessionAdvisory{.why = r.error().code}, advise_site_);
        }

        current_->retire();
        tally_.core_shutdowns.add();

        if (retiring_.gen.built())
            abandon_retiring_(false, cx.tally);
        retiring_ = Retiree{
            .slot = adopted_slot_,
            .gen = adopted_gen_,
            .seat = storage_life_,
            .mask = storage_life_ ? channel_borrows : proto::BlockSlotMask{},
            .sent = {},
            .disks = disks_ ? disks_->detach() : DiskAttachSeq{}
        };
        current_.reset();
        adopted_slot_ = proto::LinkOp::AdoptCore::kNoSlot;
        adopted_gen_ = {};
        retire_due_ = os::Deadline::in(clock(), kCoreRetireBoundNs);
        retire_t0_ = t0;
        retire_logs_ = true;
    }
    drop_owed_ = true;
}

void CoreTenancy::settle_retire(RetireEnd end, const TenancyCtx& cx) noexcept {
    TASTY_SEAT_BODY(CoreTenancy);
    const bool polling = end == RetireEnd::Poll || end == RetireEnd::Round;
    if (retiring_.gen.built()) {
        const bool home = poll_retiree_(retiring_, cx.slots);
        const bool expired = retire_due_.expired(clock());
        if (home) {
            release_retiree_(retiring_);
            retiring_ = Retiree{};
        } else if (polling && !expired) {
            settle_abandoned_(cx.slots);
            return;
        } else {
            abandon_retiring_(end != RetireEnd::Exit && expired, cx.tally);
        }
    }
    settle_abandoned_(cx.slots);
    if (!drop_owed_)
        return;
    drop_owed_ = false;

    discs_.release();

    cx.binder.release_feeder();
    if (retire_logs_) {
        retire_logs_ = false;
        const LogInstant now = log_now();
        const LogRec::CoreUnload unloaded{ms_of(now - retire_t0_)};
        log_lane_.push(unloaded, log_stamp(now));
    }
}

void CoreTenancy::drop_borrow_(const TenancyCtx& cx) noexcept {
    current_.reset();
    Retiree refused{
        .slot = adopted_slot_,
        .gen = adopted_gen_,
        .seat = storage_life_,
        .mask = {},
        .sent = {},
        .disks = disks_ ? disks_->detach() : DiskAttachSeq{}
    };
    adopted_slot_ = proto::LinkOp::AdoptCore::kNoSlot;
    adopted_gen_ = {};
    if (poll_retiree_(refused, cx.slots)) {
        release_retiree_(refused);
        return;
    }

    if (retiring_.gen.built())
        abandon_retiring_(false, cx.tally);
    retiring_ = refused;
    retire_due_ = os::Deadline::in(clock(), kCoreRetireBoundNs);
}

void CoreTenancy::release_(proto::CoreBaySlot slot, proto::BuildGeneration gen) noexcept {
    if (!in_bay(slot) || !gen.built())
        return;
    infra::at_index(released_.released_gen, slot) = gen;
    releases_.publish(released_);
}

bool CoreTenancy::poll_retiree_(Retiree& r, proto::link::BlockSlots& slots) noexcept {

    proto::NoBlockRoles none;
    for (std::uint8_t i = 0; i < proto::kBlockSlots; ++i) {
        const proto::SlotIndex si{i};
        if (!r.mask.contains(si))
            continue;
        if (!r.sent.contains(si) && slots.submit_detach(si, none)) {
            r.sent = r.sent.with(si);
            continue;
        }

        if (!r.seat || r.seat->release_slot(si))
            r.mask = r.mask.without(si);
    }

    if (r.disks.ordered() && (!disks_ || disks_->settle_attach(r.disks)))
        r.disks = {};
    return !r.held();
}

void CoreTenancy::abandon_retiring_(bool counted, SessionTally& tally) noexcept {
    if (counted) {
        tally_.core_abandons.add();
        tally.last_error = retiring_.mask.refusal(Errc::timeout, ERR_SITE());
    }
    for (Retiree& a : abandoned_) {
        if (a.gen.built())
            continue;
        a = retiring_;
        retiring_ = Retiree{};
        return;
    }

    Retiree& into = abandoned_.front();
    into.merge(retiring_);
    retiring_ = Retiree{};
}

void CoreTenancy::release_retiree_(const Retiree& r) noexcept {
    const BayGens gens = r.bay_gens();
    for (const proto::CoreBaySlot s : kAllBaySlots)
        if (infra::at_index(gens, s).built())
            release_(s, infra::at_index(gens, s));
}

void CoreTenancy::settle_abandoned_(proto::link::BlockSlots& slots) noexcept {
    for (Retiree& a : abandoned_) {
        if (!a.gen.built())
            continue;
        if (a.held() && !poll_retiree_(a, slots))
            continue;
        release_retiree_(a);
        a = Retiree{};
    }
}

}
