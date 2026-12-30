// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>
#include <optional>

#include "app/board_ops.h"
#include "app/owner_io.h"
#include "app/recents/ui_write_marks.h"
#include "infra/error.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "os/clock.h"
#include "os/deadline.h"
#include "proto/autosave_policy.h"
#include "proto/link_op.h"
#include "proto/save_stage.h"
#include "svc/types.h"

namespace mister::hal {
class IBootHandoff;
}

namespace mister::app {

class SaveStageDirector;

class BoardReboot final {
    TASTY_SEAT_RESIDENT(Main);

public:
    static constexpr std::chrono::milliseconds kSettleMs{500};

    BoardReboot(
        const os::IClock& clock,
        const recents::UiWriteMarks& ui_writes,
        infra::OptRef<IBoardReset> reset,
        infra::OptRef<ISleeper> sleeper
    ) noexcept
        : clock_(clock),
          ui_writes_(ui_writes),
          reset_(reset),
          sleeper_(sleeper) {}

    [[nodiscard]] Ex<void> reboot(bool cold, infra::OptRef<hal::IBootHandoff> page);

    [[nodiscard]] infra::Tally reboots() const noexcept { return reboots_; }

    struct CommitAllOrder {
        proto::CommitAllSeq seq{};
        bool ordered = false;
    };

    enum class Tail : std::uint8_t { BoardReset, ProgramRestart };

    struct OwedReboot {
        bool cold = true;
        Tail tail = Tail::BoardReset;
        bool ordered = false;
        proto::RebootSeq seq{};
        std::optional<CommitAllOrder> commit{};
        bool capturing = false;
    };

    enum class First : std::uint8_t { Nothing, LastSave };

    struct Tally {
        infra::Tally reboots_settled{};
        infra::Tally reboot_drain_expiries{};
        infra::Tally reboot_commit_expiries{};
    };

    static constexpr std::chrono::nanoseconds kDrainBoundNs{5'000'000'000};
    static_assert(proto::kRebootCommitBound == kDrainBoundNs);

    void settle(bool cold, OwnerIo& io, First first = First::Nothing);

    void settle_restart(OwnerIo& io, First first = First::Nothing);

    void captured(OwnerIo& io);

    [[nodiscard]] bool capturing() const noexcept { return owed_ && owed_->capturing; }

    [[nodiscard]] bool restart_due() const noexcept { return restart_due_; }

    void quiesced(SaveStageDirector& director);

    [[nodiscard]] bool watch(
        SaveStageDirector& director,
        infra::OptRef<hal::IBootHandoff> page,
        OwnerIo& io
    );

    void finish(infra::OptRef<hal::IBootHandoff> page, OwnerIo& io);

    [[nodiscard]] const std::optional<OwedReboot>& owed() const noexcept { return owed_; }

    [[nodiscard]] bool committing() const noexcept { return owed_ && owed_->commit.has_value(); }

    [[nodiscard]] const os::Deadline& due() const noexcept { return due_; }

    [[nodiscard]] proto::RebootSeq seq() const noexcept { return seq_; }

    [[nodiscard]] bool failed() const noexcept { return failed_; }

    [[nodiscard]] const Tally& tally() const noexcept { return tally_; }

private:
    void settle_(bool cold, Tail tail, OwnerIo& io, First first);
    void order_quiesce_(OwnerIo& io);
    void commit_(SaveStageDirector& director);

    const os::IClock& clock_;
    const recents::UiWriteMarks& ui_writes_;
    infra::OptRef<IBoardReset> reset_{};
    infra::OptRef<ISleeper> sleeper_{};
    infra::Tally reboots_{};
    proto::RebootSeq seq_{};
    proto::CommitAllSeq commit_seq_{};
    std::optional<OwedReboot> owed_{};
    os::Deadline due_ = os::Deadline::immediate();
    bool failed_ = false;
    bool restart_due_ = false;
    Tally tally_{};
};

}
