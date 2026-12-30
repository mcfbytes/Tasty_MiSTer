// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/board_reboot.h"
#include "app/owner_push.h"

#include <unistd.h>

#include <chrono>

#include "app/save_stage_director.h"
#include "hal/boot_handoff.h"
#include "infra/prelude.h"

namespace mister::app {

Ex<void> BoardReboot::reboot(bool cold, infra::OptRef<hal::IBootHandoff> page) {
    TASTY_SEAT_BODY(BoardReboot);
    reboots_.add();
    ::sync();
    sleep_ms(sleeper_, kSettleMs);

    if (page)
        (void)page->write_reboot_flag(!cold);
    if (!reset_)
        return std::unexpected(Error{Errc::bridge_state, ERR_SITE(), 0});
    reset_->board_reset();
    return {};
}

void BoardReboot::settle(bool cold, OwnerIo& io, First first) {
    TASTY_SEAT_BODY(BoardReboot);
    settle_(cold, Tail::BoardReset, io, first);
}

void BoardReboot::settle_restart(OwnerIo& io, First first) {
    TASTY_SEAT_BODY(BoardReboot);
    settle_(true, Tail::ProgramRestart, io, first);
}

void BoardReboot::settle_(bool cold, Tail tail, OwnerIo& io, First first) {
    TASTY_SEAT_BODY(BoardReboot);

    if (owed_) {
        if (first == First::Nothing)
            captured(io);
        return;
    }
    seq_ = seq_.next();
    owed_ = OwedReboot{
        .cold = cold,
        .tail = tail,
        .seq = seq_,
        .capturing = first == First::LastSave
    };
    if (!owed_->capturing)
        order_quiesce_(io);
}

void BoardReboot::order_quiesce_(OwnerIo& io) {
    owed_->ordered = push_refusing(
        io,
        proto::LinkOp::RebootNow{.cold = owed_->cold, .quiesce = true, .seq = owed_->seq}
    );
    due_ = os::Deadline::in(clock_, kDrainBoundNs);
}

void BoardReboot::captured(OwnerIo& io) {
    TASTY_SEAT_BODY(BoardReboot);
    if (!capturing())
        return;
    owed_->capturing = false;
    order_quiesce_(io);
}

void BoardReboot::quiesced(SaveStageDirector& director) {
    TASTY_SEAT_BODY(BoardReboot);
    if (!owed_ || owed_->commit || owed_->capturing || restart_due_)
        return;
    commit_(director);
}

void BoardReboot::commit_(SaveStageDirector& director) {
    commit_seq_ = commit_seq_.next();
    owed_->commit = CommitAllOrder{
        .seq = commit_seq_,
        .ordered = director.order_commit_all(commit_seq_)
    };
    due_ = os::Deadline::in(clock_, proto::kRebootCommitBound);
}

bool BoardReboot::watch(
    SaveStageDirector& director,
    infra::OptRef<hal::IBootHandoff> page,
    OwnerIo& io
) {
    TASTY_SEAT_BODY(BoardReboot);
    if (!owed_)
        return false;
    if (restart_due_)
        return true;
    if (owed_->capturing)
        return true;
    if (auto& commit = owed_->commit) {
        if (!commit->ordered)
            commit->ordered = director.order_commit_all(commit->seq);
        if (commit->ordered && director.commit_all_served(commit->seq) && ui_writes_.settled()) {
            finish(page, io);
            return owed_.has_value();
        }
        if (!due_.expired(clock_))
            return true;
        tally_.reboot_commit_expiries.add();
        finish(page, io);
        return owed_.has_value();
    }
    if (!owed_->ordered) {

        owed_->ordered = io.inbox.push(
            proto::LinkOp::RebootNow{.cold = owed_->cold, .quiesce = true, .seq = owed_->seq}
        );
    }
    if (!due_.expired(clock_))
        return true;

    tally_.reboot_drain_expiries.add();
    commit_(director);
    return true;
}

void BoardReboot::finish(infra::OptRef<hal::IBootHandoff> page, OwnerIo& io) {
    TASTY_SEAT_BODY(BoardReboot);

    if (owed_ && owed_->tail == Tail::ProgramRestart) {
        restart_due_ = true;
        return;
    }
    const bool cold = owed_ ? owed_->cold : true;
    owed_.reset();
    tally_.reboots_settled.add();
    (void)reboot(cold, page);

    (void)push_refusing(io, proto::LinkOp::RebootNow{.cold = cold, .quiesce = false});
    failed_ = true;
}

}
