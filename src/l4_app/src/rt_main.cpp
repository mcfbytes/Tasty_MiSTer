// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/rt_main.h"

#include <algorithm>
#include <array>
#include <tuple>
#include <type_traits>

#include "hal/disk_lamp.h"

#include "app/input/input_emit.h"
#include "app/osd_wire.h"
#include "app/delivered.h"
#include "app/link_session.h"
#include "app/link_op_facts.h"
#include "app/link_op_producers.h"
#include "app/core_frame_counter.h"
#include "app/disk_relays.h"
#include "app/replay/replay_gate.h"
#include "app/round_budget.h"
#include "app/save_upload_relay.h"
#include "app/launcher/scanout_relay.h"
#include "app/video_wire.h"
#include "infra/message_sum.h"
#include "infra/prelude.h"
#include "proto/link/spi_fio_queue.h"
#include "proto/link_op.h"
#include "reactor/executive.h"
#include "reactor/round_timer.h"
#include "reactor/round_timing.h"

namespace mister::app {

static_assert(
    hal::DiskLamp::kTick == std::chrono::nanoseconds{reactor::kTickNs},
    "DiskLamp::kTick must be the executive's tick"
);

namespace {

using Kind = proto::LinkOp::Kind;
using OffLinkCount = LinkSession::OffLinkCount;

enum class OffLinkPass : std::uint8_t { Cross, Hold, Refuse };

constexpr std::array kSessionCrosses{
    Kind::BindDecoders,
    Kind::BindFacts,
    Kind::BindConfig,
    Kind::BindUart,
    Kind::BindIdentity,
    Kind::AbortSwitch,
    Kind::RebootNow,
    Kind::DropCore,
    Kind::LoadFacts,
    Kind::OcramRun,
    Kind::SetKeyMap,
    Kind::EndLoading
};

constexpr std::array kSessionHeld{
    Kind::ApplyCore,
    Kind::AdoptCore,
    Kind::SessionUp,
    Kind::CoreReset,
    Kind::MailboxWrite,
    Kind::RearmLink,
    Kind::ApplyUart
};

constexpr std::array kSlotKinds{
    Kind::OsdFlush,
    Kind::BindSlot,
    Kind::FileTx,
    Kind::BindFacts,
    Kind::BindConfig,
    Kind::BindUart,
    Kind::BindSlotConfig,
    Kind::BindMount,
    Kind::BindIdentity,
    Kind::StageMount,
    Kind::StagePayload,
    Kind::StageCheats,
    Kind::LoadFacts,
    Kind::AttachSave,
    Kind::PlainDownload
};

[[nodiscard]] constexpr OffLinkPass off_link_pass_for(Kind k) noexcept {
    switch (target_for(k)) {
        case OpTarget::Mount:
        case OpTarget::Transfer:
        case OpTarget::Options:
        case OpTarget::kCount:
            return OffLinkPass::Cross;
        case OpTarget::Session:
            return std::ranges::contains(kSessionHeld, k) ? OffLinkPass::Hold : OffLinkPass::Cross;
        case OpTarget::Wire:
        case OpTarget::Frame:
            return std::ranges::contains(kSlotKinds, k) ? OffLinkPass::Refuse : OffLinkPass::Hold;
    }
    return OffLinkPass::Cross;
}

inline constexpr auto kUnproducedByKind = [] {
    std::array<bool, infra::ordinal(Kind::kCount)> flags{};
    std::apply(
        [&flags](auto... entry) {
            ((flags[infra::ordinal(decltype(entry)::kKind)] = detail::IsOpUnproduced<
                  decltype(entry)>::value),
             ...);
        },
        LinkOpProducers{}
    );
    return flags;
}();

[[nodiscard]] consteval bool unproduced(Kind k) {
    return kUnproducedByKind[infra::ordinal(k)];
}

[[nodiscard]] consteval bool off_link_policy_holds() {
    for (const LinkOpFacts& row : kLinkOpFacts) {
        const OffLinkPass pass = off_link_pass_for(row.kind);
        const bool wire = row.target == OpTarget::Wire || row.target == OpTarget::Frame;
        const bool lane = row.target == OpTarget::Mount
            || row.target == OpTarget::Transfer
            || row.target == OpTarget::Options;
        if (wire && pass == OffLinkPass::Cross)
            return false;
        if (lane && pass != OffLinkPass::Cross)
            return false;
        if (row.target == OpTarget::Session
            && std::ranges::contains(kSessionCrosses, row.kind)
                == std::ranges::contains(kSessionHeld, row.kind))
            return false;
        if (pass == OffLinkPass::Hold && std::ranges::contains(kSlotKinds, row.kind))
            return false;
        if (pass == OffLinkPass::Refuse && !unproduced(row.kind))
            return false;
    }
    for (const Kind k : kSessionCrosses)
        if (target_for(k) != OpTarget::Session)
            return false;
    for (const Kind k : kSessionHeld)
        if (target_for(k) != OpTarget::Session)
            return false;
    return true;
}

static_assert(
    off_link_policy_holds(),
    "off-link: no Wire op crosses, the lane crosses, each Session kind is named once, "
    "a held kind names no slot and a refused kind has no producer"
);

static_assert(
    off_link_pass_for(Kind::DropCore) == OffLinkPass::Cross
    && off_link_pass_for(Kind::OcramRun) == OffLinkPass::Cross
    && off_link_pass_for(Kind::LoadFacts) == OffLinkPass::Cross
    && off_link_pass_for(Kind::AbortSwitch) == OffLinkPass::Cross
);
static_assert(
    off_link_pass_for(Kind::SaveUpload) == OffLinkPass::Hold
    && off_link_pass_for(Kind::WriteStatus) == OffLinkPass::Hold
    && off_link_pass_for(Kind::SaveAsk) == OffLinkPass::Cross
);

static_assert(std::is_same_v<decltype(VideoWire::Wiring::link_tx), LinkTxChannel<SeatTag::Ui>&>);

}

void RtMain::start() noexcept {
    TASTY_SEAT_BODY(RtMain);
    stopping_ = false;
    exec_.enter();
    result_ = {};

    park_.wait(park_ms());
    loop_();
    result_ = exec_.fault();
}

void RtMain::stop() noexcept {
    exec_.stop();
}

Ex<void> RtMain::result() const noexcept {
    TASTY_SEAT_BODY(RtMain);
    return result_;
}

void RtMain::serve() noexcept {
    const bool tick = exec_.dispatch_ready();

    if (exec_.take_stop()) {
        stopping_ = true;
        return;
    }

    RoundBudget budget{round_budget_words_};
    round(tick);

    if (transfer_holds_()) {
        exec_.end_round(reactor::RoundTail::StepsOnly);
        return;
    }
    exec_.service_round();
    if (wire_held_()) {
        exec_.end_round(reactor::RoundTail::Idle);
        return;
    }

    const FioStep fio = drain_fio_(budget);
    const bool wrote = fio != FioStep::Drained
        && exec_.round_unclaimed()
        && osd_
        && !switch_window_()
        && osd_->flush_one();
    const bool worked = fio != FioStep::Quiet || wrote;
    exec_.end_round(worked ? reactor::RoundTail::Worked : reactor::RoundTail::Idle);
}

void RtMain::settle() noexcept {
    exec_.settle();
}

RtMain::FioStep RtMain::drain_fio_(RoundBudget& budget) noexcept {

    if (session_) {
        budget.debit(RoundAct::Disk, session_->disks().take_round_words());
        budget.debit(RoundAct::Mailbox, session_->mailbox().take_round_words());
    }

    if (replay_)
        budget.debit(RoundAct::Replay, replay_->gate().take_round_words());
    if (frames_)
        budget.debit(RoundAct::Frames, frames_->take_round_words());
    if (scanout_)
        budget.debit(RoundAct::Scanout, scanout_->take_round_words());
    if (!session_)
        return FioStep::Quiet;

    budget.debit(RoundAct::Saves, session_->saves().take_round_words());
    proto::link::SpiFioQueue& q = session_->binder().fio_queue();

    const bool parked = session_->park().engaged();
    if (parked && !session_->saves().holds_fio()) {
        q.abandon();
        return FioStep::Wrote;
    }

    session_->service_saves(budget.remaining());
    const proto::FioWordCount saved = session_->saves().take_round_words();
    budget.debit(RoundAct::Saves, saved);
    const FioStep relay = saved != proto::FioWordCount{} ? FioStep::Wrote : FioStep::Quiet;
    if (parked)
        return relay;
    return q.drain(budget.remaining()) != proto::FioWordCount{} ? FioStep::Drained : relay;
}

struct RtMain::RoundPass {
    bool tick = false;
    LinkSession::RoundEntry entry{};
};

void RtMain::round(bool tick) {
    TASTY_SEAT_BODY(RtMain);
    RoundPass pass{.tick = tick};
    for (const RoundStep what : kRoundOrder)
        if (!step_(what, pass))
            return;
}

bool RtMain::step_(RoundStep what, RoundPass& pass) {
    switch (what) {
        case RoundStep::NoteSwitchEnter:
            note_switch_();
            return true;

        case RoundStep::EdgeReset:
            if (input_)
                input_->apply_edge_reset();
            return true;

        case RoundStep::SessionPoll:
            if (session_)
                pass.entry = session_->poll(pass.tick);
            return true;
        case RoundStep::DrainOps:
            if (session_)
                drain_ops();
            return true;
        case RoundStep::SessionTick:
            if (session_)
                session_->tick(pass.entry);
            return true;
        case RoundStep::WireHeldReturn:
            if (session_ && wire_held_()) {
                note_switch_();
                return false;
            }
            return true;

        case RoundStep::ReapStorage:
            if (session_)
                session_->reap_storage();
            return true;

        case RoundStep::ReplayStep:
            replay_step_();
            return true;

        case RoundStep::InputRelay:
            if (input_)
                input_->relay(replay_ && replay_->gate().armed());
            return true;

        case RoundStep::FramesStep:
            frames_step_();
            return true;

        case RoundStep::ScanoutStep:
            scanout_step_();
            return true;

        case RoundStep::LampRound:
            if (lamp_)
                lamp_->lamp().on_round(pass.tick, lamp_->disk_activity());
            return true;

        case RoundStep::InputRound:
            if (input_)
                input_->on_rt_round(pass.tick, core_edge_seq_(), session_live_());
            return true;

        case RoundStep::OsdMaskPoll:
            if (pass.tick && session_)
                session_->poll_osd_mask();
            return true;
        case RoundStep::NoteSwitchExit:
            note_switch_();
            return true;
        case RoundStep::kCount:
            return true;
    }
    return true;
}

void RtMain::drain_ops() noexcept {
    if (!session_)
        return;

    const bool save_window = session_->saves().holds_fio();

    bool closed = session_->park().engaged();
    OpRoundBudget link_ops{kLinkOpBudget};
    if (!save_window) {
        drain_(session_->link_inbox(), link_ops, closed);
        closed = closed || session_->park().engaged();
        drain_(session_->ui_inbox(), link_ops, closed);
    }

    if (input_kick_)
        input_kick_->consume();
    OpRoundBudget input_ops{kInputOpBudget};
    drain_(session_->input_inbox(), input_ops, closed);
}

template <SeatTag Producer>
void RtMain::drain_(
    LinkTxChannel<Producer>& inbox,
    OpRoundBudget& budget,
    bool windows_closed
) noexcept {
    constexpr bool pads = Producer == SeatTag::Input;

    constexpr bool pieces = Producer == SeatTag::Main;
    while (!budget.exhausted() && (pieces || !wire_held_())) {
        const bool dat_held = pieces && dat_window_held_();

        const bool off_link = pieces && !dat_held && off_link_sole_hold_();
        const bool admits = dat_held || off_link;
        if (pieces && wire_held_() && !admits)
            break;

        std::optional<proto::LinkOp> op{};
        if (pieces && !off_link)
            op = off_link_held_.pop();
        if (!op)
            op = inbox.pop();
        if (!op) {

            if (pieces && session_)
                session_->release_window();
            break;
        }
        budget.take();
        const auto kind = infra::kind_of(*op);
        if (off_link && !off_link_crosses_(*op))
            continue;

        if (dat_held && dat_hold_for(kind) == DatHold::Release) {
            session_->release_window();
        }

        if (pads && replay_ && replay_->gate().suppresses(*op))
            continue;

        if (pads && session_->drops_live_pad(*op))
            continue;
        const infra::Tally resets = session_->tally().resets_pulsed;
        const Delivered d = session_->deliver(*op, inbox, windows_closed);

        if (timer_ && round_class_for(kind) == RoundClass::Lifecycle) {
            timer_->note_lifecycle(reactor::RoundLifecycle::Rung);
        }

        if (replay_ && d.edge == Delivered::Edge::DownloadClosed) {
            if (const auto end = session_->last_download())
                replay_->gate().note_download_end(*end);
        }

        if (replay_ && session_->tally().resets_pulsed != resets)
            replay_->gate().note_core_reset();

        if (d.round_spent && round_cost_for(kind) == RoundCost::Payload)
            break;
    }
}

bool RtMain::off_link_crosses_(const proto::LinkOp& op) noexcept {
    const OffLinkPass pass = off_link_pass_for(infra::kind_of(op));
    if (pass == OffLinkPass::Cross)
        return true;
    if (pass == OffLinkPass::Hold) {
        if (!off_link_held_.push(op))
            session_->count_off_link(OffLinkCount::Overflowed);
        return false;
    }
    session_->count_off_link(OffLinkCount::Refused);
    return false;
}

void RtMain::scanout_step_() noexcept {
    if (!scanout_)
        return;

    using Wire = launcher::ScanoutRelay::Wire;
    if (!scanout_->collect()) {
        scanout_->step(Wire::Held);
        return;
    }
    if (session_ && session_->session_starting())
        scanout_->step(Wire::CoreStarting);
    else if (
        wire_held_()
        || (session_
            && (session_->park().engaged()
                || !session_->ui_inbox().drained()
                || !session_->prelude_settled()))
    )
        scanout_->step(Wire::Held);
    else
        scanout_->step(Wire::Ready);
}

bool RtMain::replay_ready_() const noexcept {
    return session_live_() && (!session_ || !session_->park().engaged());
}

void RtMain::replay_step_() noexcept {
    if (!replay_)
        return;
    const proto::LateAnswers late = session_ ? session_->take_late_answers() : proto::LateAnswers{};
    replay_->gate().tick(
        replay_ready_(),
        core_edge_seq_(),
        late,
        static_cast<std::uint32_t>(replay_->ring().size())
    );
    for (unsigned n = 0; n < replay::ReplayGate::kReplayBudget && replay_->gate().wants_record();
         ++n) {
        const auto m = replay_->ring().pop();
        if (!m)
            break;
        infra::dispatch<infra::AllRouted>(*m, replay_->gate());
    }
    replay_->gate().settle();
}

void RtMain::frames_step_() noexcept {
    if (!frames_)
        return;
    MoviePosition movie = kNoMovieFrame;
    if (replay_ && replay_->gate().armed())
        movie = replay_->gate().status().movie_frame.value_or(kNoMovieFrame);
    frames_->settle(replay_ready_(), core_edge_seq_(), movie);
}

Ex<void> RtMain::pump_boot() {

    if (!session_ || exec_.run_entered()) {
        return std::unexpected(Error{Errc::negotiation, ERR_SITE(), 0u});
    }
    LinkSession& s = *session_;
    if (!s.session_starting()) {
        return std::unexpected(
            Error{Errc::negotiation, ERR_SITE(), static_cast<std::uint32_t>(s.state())}
        );
    }
    while (s.session_starting()) {

        if (const infra::OptRef<IStopSignal> stop = s.board_ops().stop;
            stop && stop->stop_requested()) {
            return std::unexpected(
                Error{Errc::cancelled, ERR_SITE(), static_cast<std::uint32_t>(s.state())}
            );
        }

        s.settle_frames();
        drain_ops();

        s.disks().pump_on_caller();
        s.settle_boot_slot_mount();

        if (s.wire_hold() != LinkSession::WireHold::Frames)
            s.binder().service_on_caller();
        if (s.session_starting()) {
            return std::unexpected(
                Error{Errc::would_block, ERR_SITE(), static_cast<std::uint32_t>(s.state())}
            );
        }
    }
    return {};
}

bool RtMain::switch_window_() const noexcept {
    return session_ && (session_->session_starting() || session_->park().engaged());
}

bool RtMain::wire_held_() const noexcept {
    return session_ && session_->wire_held();
}

bool RtMain::dat_window_held_() const noexcept {
    return session_ && session_->held().dat_window_held();
}

bool RtMain::off_link_sole_hold_() const noexcept {
    return session_ && session_->held().off_link_sole_hold();
}

bool RtMain::transfer_holds_() const noexcept {
    if (!session_)
        return false;
    const LinkSession::WireHold hold = session_->wire_hold();
    return hold == LinkSession::WireHold::Transfer || hold == LinkSession::WireHold::Frames;
}

bool RtMain::session_live_() const noexcept {
    return !session_ || session_->liveness().session_live();
}

CoreEdgeSeq RtMain::core_edge_seq_() const noexcept {
    return session_ ? session_->core_edge_seq() : CoreEdgeSeq{};
}

void RtMain::note_switch_() const noexcept {
    if (timer_ && switch_window_())
        timer_->note_lifecycle(reactor::RoundLifecycle::Switch);
}

}
