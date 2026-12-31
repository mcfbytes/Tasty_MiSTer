// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/core_switch.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>

#include "app/front_end_image.h"
#include "app/owner_push.h"
#include "infra/prelude.h"
#include "os/file_create.h"

namespace mister::app {

bool CoreSwitch::validate(const UiRequest::LoadCore& req) {
    TASTY_SEAT_BODY(CoreSwitch);
    return validate_load(vfs_, req);
}

bool CoreSwitch::belt_open(
    const UiRequest::LoadCore& req,
    CorrelationTag tag,
    const Gate& gate,
    OwnerIo& io
) noexcept {
    TASTY_SEAT_BODY(CoreSwitch);
    const auto refuse = [&](Errc code) {
        tally_.load_core_refusals.add();
        publish_refusal_(UiRequest::Kind::LoadCore, code, tag, io);
    };

    if (req.xml >= XmlKind::Mgl) {
        refuse(Errc::bad_format);
        return false;
    }
    if (switch_standing_ || gate.recovering || gate.reboot_failed || gate.reboot_owed) {
        refuse(Errc::negotiation);
        return false;
    }
    return true;
}

bool CoreSwitch::settle_ask(
    const UiRequest::LoadCore& req,
    CorrelationTag tag,
    Asked asked,
    OwnerIo& io
) noexcept {
    TASTY_SEAT_BODY(CoreSwitch);

    if (asked == Asked::Invalid || asked == Asked::Refused) {

        if (tag != kUncaused)
            publish_refusal_(UiRequest::Kind::LoadCore, refused_why_, tag, io);
        return false;
    }
    if (const std::optional<HeldLoad> prior = std::exchange(held_load_, std::nullopt)) {
        tally_.loads_cancelled.add();
        publish_refusal_(UiRequest::Kind::LoadCore, Errc::cancelled, prior->tag, io);
    }

    if (asked == Asked::NoRoom) {
        held_load_.emplace(HeldLoad{.req = req, .tag = tag});
        tally_.loads_held.add();
        return false;
    }
    return true;
}

bool CoreSwitch::teardown_fits(
    bool lane_drops,
    const LinkTxChannel<SeatTag::Main>& inbox
) const noexcept {
    TASTY_SEAT_BODY(CoreSwitch);
    return proto::kLinkTxCapacity - inbox.ring().size() >= kTeardownOps + (lane_drops ? 1u : 0u);
}

bool CoreSwitch::held_ready(
    const Gate& gate,
    const LinkTxChannel<SeatTag::Main>& inbox
) const noexcept {
    TASTY_SEAT_BODY(CoreSwitch);
    return held_load_
        && !switch_standing_
        && !gate.recovering
        && teardown_fits(gate.lane_drops, inbox);
}

void CoreSwitch::publish_no_room(CorrelationTag tag, OwnerIo& io) noexcept {
    TASTY_SEAT_BODY(CoreSwitch);
    publish_refusal_(UiRequest::Kind::LoadCore, Errc::would_block, tag, io);
}

void CoreSwitch::pause_for_teardown() noexcept {
    TASTY_SEAT_BODY(CoreSwitch);
    switch_programmed_ = false;

    if (last_order_ && !switch_standing_) {
        last_order_.reset();
        tally_.orders_superseded.add();
    }
    pause_seats_(gen_, hal::PauseEdge::Ask);
    receipt_.reset();
    minted_ = proto::BindGeneration{};
    lease_hold_.reset();
}

void CoreSwitch::tear_down(
    const UiRequest::LoadCore& req,
    CorrelationTag tag,
    const Gate& gate,
    OwnerIo& io
) noexcept {
    TASTY_SEAT_BODY(CoreSwitch);

    const bool rerun = tag == kUncaused && req.path == pending_.path;
    if (!rerun)
        pending_tag_ = tag;
    pending_ = req;

    const bool replaces = !req.path.empty() && !gate.fabric_unconfigured;
    order_teardown(replaces ? gate.picture : proto::LinkOp::TeardownPicture::Leave, io);
    switch_standing_ = true;
}

bool CoreSwitch::push_last_order(OwnerIo& io) noexcept {
    TASTY_SEAT_BODY(CoreSwitch);
    if (!last_order_)
        return true;
    if (!io.inbox.push(*last_order_))
        return false;
    last_order_.reset();
    switch_standing_ = false;
    resume_seats_();
    park_.end();
    return true;
}

void CoreSwitch::pause_seats_(proto::BindGeneration gen, hal::PauseEdge edge) noexcept {
    for (const GrantedSeat& s : seats_)
        if (s.granted() && s.pause_at == edge)
            s.latch->pause(gen.pause_gen());
}

void CoreSwitch::resume_seats_() noexcept {
    for (const GrantedSeat& s : seats_)
        if (s.granted())
            s.latch->resume();
}

bool CoreSwitch::storage_paused() const noexcept {
    TASTY_SEAT_BODY(CoreSwitch);
    for (const GrantedSeat& s : seats_)
        if (s.granted() && s.pause_at == hal::PauseEdge::Receipt && !s.latch->asked().is_none())
            return true;
    return false;
}

void CoreSwitch::resume_storage() noexcept {
    TASTY_SEAT_BODY(CoreSwitch);
    for (const GrantedSeat& s : seats_)
        if (s.granted() && s.pause_at == hal::PauseEdge::Receipt)
            s.latch->resume();
}

bool CoreSwitch::seats_paused_(proto::BindGeneration gen) const noexcept {
    for (const GrantedSeat& s : seats_)
        if (s.granted() && !s.latch->paused_at(gen.pause_gen()))
            return false;
    return true;
}

bool CoreSwitch::mapping_owner_late_(proto::BindGeneration gen) const noexcept {
    for (const GrantedSeat& s : seats_)
        if (s.granted() && s.ddr == hal::DdrMapping::Owner && !s.latch->paused_at(gen.pause_gen()))
            return true;
    return false;
}

bool CoreSwitch::program_owed(bool recovering) const noexcept {
    TASTY_SEAT_BODY(CoreSwitch);
    return receipt_.has_value() && !recovering && seats_paused_(gen_);
}

bool CoreSwitch::receipt_owed() const noexcept {
    TASTY_SEAT_BODY(CoreSwitch);
    return switch_standing_ && minted_ != gen_ && park_.answered(gen_.pause_gen()).has_value();
}

unsigned CoreSwitch::take_park_acks() {
    TASTY_SEAT_BODY(CoreSwitch);
    if (!switch_standing_ || minted_ == gen_)
        return 0;
    auto receipt = park_.answered(gen_.pause_gen());
    if (!receipt)
        return 0;
    minted_ = gen_;

    receipt_.emplace(std::move(*receipt));

    pause_seats_(gen_, hal::PauseEdge::Receipt);
    pause_due_ = os::Deadline::in(clock_, kPauseDeadlineNs);
    return 1;
}

std::optional<CoreSwitch::Barrier> CoreSwitch::try_program(
    CoreBuilder& builder,
    bool recovering,
    OwnerIo& io
) {
    TASTY_SEAT_BODY(CoreSwitch);
    if (!receipt_ || recovering)
        return std::nullopt;
    const bool all = seats_paused_(gen_);
    if (!all && !pause_due_.expired(clock_))
        return std::nullopt;

    if (!all && mapping_owner_late_(gen_)) {
        io.tally.crossed.pause_expiries.add();
        receipt_.reset();
        return Barrier{.opened = Barrier::Opened::Wedged, .program = Programmed::NotNeeded};
    }

    if (hold_on_lease_(builder, io))
        return std::nullopt;

    std::optional<AllLeasesHome> home = builder.leases_home(*receipt_, infra::OptRef{io.lane});
    if (!home)
        return std::nullopt;

    if (!all)
        io.tally.crossed.pause_expiries.add();
    const Barrier::Opened opened = all ? Barrier::Opened::Acked : Barrier::Opened::Expired;
    const ParkReceipt r = std::move(*receipt_);
    receipt_.reset();
    (void)os::remove_file("/tmp/GAMEID");

    (void)os::remove_file("/tmp/CONFSTR");
    const Ran ran = program_(r, std::move(*home), builder);
    pending_step_arg_ = step_arg(ran.program);
    if (ran.program == Programmed::Failed)
        program_error_ = tally_.last_program_error.code;

    if (ran.program == Programmed::Ok)
        switch_programmed_ = true;

    if (ran.program != Programmed::Ok)
        programmer_.restore_scanout(after_black_());
    if (ran.program == Programmed::Failed)
        end(proto::LinkOp::ApplyCore{.loaded = pending_step_arg_.loaded, .gen = gen_}, io);
    return Barrier{.opened = opened, .program = ran.program, .driven = ran.driven};
}

hal::AfterBlack CoreSwitch::after_black_() const noexcept {
    const bool owed = !pending_.path.empty()
        && !names_front_end_image(pending_.path.view(), pending_.xml);
    return owed ? hal::AfterBlack::LoadFollows : hal::AfterBlack::Rest;
}

bool CoreSwitch::hold_on_lease_(CoreBuilder& builder, OwnerIo& io) noexcept {

    if (builder.lends().retire_all()) {
        lease_hold_.reset();
        return false;
    }
    if (!lease_hold_) {
        lease_hold_ = LeaseHold{.since = os::Deadline::in(clock_, kLeaseHoldWarnNs)};
        builder.count_lease_hold(false, infra::OptRef{io.lane});
        return true;
    }
    if (!lease_hold_->warned && lease_hold_->since.expired(clock_)) {
        lease_hold_->warned = true;
        builder.count_lease_hold(true, infra::OptRef{io.lane});
        std::fprintf(
            stderr,
            "mister: core switch %s held: an LW lease (T-IO's sector or SYS, T-UI's OSD, "
            "T-INPUT's pad) is still out; the FPGA is not programmed while it is\n",
            gen_.text().c_str()
        );
        advise_switch_held_(io);
    }
    return true;
}

Ex<hal::EntryVerdict> CoreSwitch::admit_(const UiRequest::LoadCore& req) {
    if (req.path.empty() || !programmer_.gates_entry())
        return hal::EntryVerdict::no_gate();
    auto rel = resolve_bitstream(vfs_, req.path.view(), req.xml);
    if (!rel)
        return std::unexpected(rel.error());
    return programmer_.admit(*rel);
}

CoreSwitch::Ran CoreSwitch::program_(
    const ParkReceipt& receipt,
    AllLeasesHome home,
    CoreBuilder& builder
) {

    if (pending_.path.empty())
        return {.program = Programmed::NotNeeded};

    auto rel = resolve_bitstream(vfs_, pending_.path.view(), pending_.xml);
    if (!rel) {
        tally_.last_program_error = rel.error();
        tally_.programs_failed.add();
        return {.program = Programmed::Failed};
    }
    tally_.programs_run.add();
    const Ex<void> took = programmer_.program(
        receipt,
        std::move(home),
        *rel,
        infra::OptRef<IProgramGuard>{static_cast<IProgramGuard&>(builder.ocram())},
        pending_verdict_
    );
    if (!took) {
        tally_.last_program_error = took.error();
        tally_.programs_failed.add();
    }
    return {.program = took ? Programmed::Ok : Programmed::Failed, .driven = true};
}

Ex<hal::RbfDigest> CoreSwitch::pending_image_digest() {
    TASTY_SEAT_BODY(CoreSwitch);
    const auto rel = resolve_bitstream(vfs_, pending_.path.view(), pending_.xml);
    if (!rel)
        return std::unexpected(rel.error());
    return programmer_.image_digest(*rel);
}

CoreSwitch::BootProgram CoreSwitch::program_at_boot(CoreBuilder& builder) {
    TASTY_SEAT_BODY(CoreSwitch);
    if (pending_.path.empty())
        return {.program = Programmed::NotNeeded};

    auto verdict = admit_(pending_);
    if (!verdict) {
        tally_.last_program_error = verdict.error();
        program_error_ = verdict.error().code;
        tally_.programs_failed.add();
        return {.program = Programmed::Failed, .refused = true};
    }
    pending_verdict_ = *verdict;
    auto rel = resolve_bitstream(vfs_, pending_.path.view(), pending_.xml);
    if (!rel) {
        tally_.last_program_error = rel.error();
        tally_.programs_failed.add();
        return {.program = Programmed::Failed};
    }

    std::optional<AllLeasesHome> home = builder.nothing_lent();
    if (!home) {
        tally_.programs_failed.add();
        return {.program = Programmed::Failed};
    }
    tally_.programs_run.add();
    const Ex<void> took = programmer_.program_at_boot(
        std::move(*home),
        *rel,
        infra::OptRef<IProgramGuard>{static_cast<IProgramGuard&>(builder.ocram())},
        pending_verdict_
    );
    if (!took) {
        tally_.last_program_error = took.error();
        program_error_ = took.error().code;
        tally_.programs_failed.add();
    }
    return {.program = took ? Programmed::Ok : Programmed::Failed, .driven = true};
}

CoreSwitch::StepArg CoreSwitch::step_arg(Programmed p) const noexcept {
    TASTY_SEAT_BODY(CoreSwitch);

    if (p == Programmed::NotNeeded)
        return StepArg{.loaded = true};
    return StepArg{.loaded = p == Programmed::Ok};
}

std::optional<Errc> CoreSwitch::file_fault() const noexcept {
    TASTY_SEAT_BODY(CoreSwitch);
    static constexpr std::array kFileFaults{
        Errc::base_mismatch,
        Errc::manifest_missing,
        Errc::manifest_unusable,
        Errc::manifest_mismatch,
        Errc::manifest_unknown_map
    };
    if (!program_error_ || !std::ranges::contains(kFileFaults, *program_error_))
        return std::nullopt;
    return program_error_;
}

bool CoreSwitch::refuse_in_switch(
    UiRequest::Kind kind,
    CorrelationTag tag,
    bool reboot_owed,
    OwnerIo& io
) noexcept {
    TASTY_SEAT_BODY(CoreSwitch);
    if (reboot_owed) {

        io.tally.reboot_refusals.add();
        publish_refusal_(kind, Errc::negotiation, tag, io);
        return true;
    }
    if (!switch_standing_)
        return false;
    tally_.switch_belt_refusals.add();
    publish_refusal_(kind, Errc::negotiation, tag, io);
    return true;
}

void CoreSwitch::order_teardown(proto::LinkOp::TeardownPicture picture, OwnerIo& io) noexcept {
    TASTY_SEAT_BODY(CoreSwitch);
    (void)push_dropping(io, proto::LinkOp::DropCore{});
    (void)push_refusing(
        io,
        proto::LinkOp::BindDecoders{.table = proto::LinkOp::DecoderTable::Census, .gen = gen_}
    );
    (void)push_dropping(io, proto::LinkOp::HoldReset{.picture = picture});
}

void CoreSwitch::publish_refusal_(
    UiRequest::Kind which,
    Errc code,
    CorrelationTag tag,
    OwnerIo& io
) noexcept {
    io.events.push(
        Event::RequestRefused{.which = which, .why = code},
        Event::Head{ERR_SITE(), {}, tag}
    );
}

void CoreSwitch::advise_switch_held_(OwnerIo& io) noexcept {
    io.events.push(
        Event::SessionAdvisory{.why = Errc::busy},
        Event::Head{ERR_SITE(), {}, kUncaused}
    );
}

void CoreSwitch::advise_switch_failed_(Errc code, OwnerIo& io) noexcept {

    io.events.push(Event::SessionAdvisory{.why = code}, Event::Head{ERR_SITE(), {}, kUncaused});
}

}
