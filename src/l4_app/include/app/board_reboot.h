// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>
#include <optional>

#include "app/board_ops.h"
#include "app/link_tx_channel.h"
#include "app/owner_tally.h"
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
        LinkTxChannel<SeatTag::Main>& inbox,
        OwnerTally& owner_tally,
        SaveStageDirector& director,
        infra::OptRef<hal::IBootHandoff> handoff,
        infra::OptRef<IBoardReset> reset,
        infra::OptRef<ISleeper> sleeper
    ) noexcept
        : clock_(clock),
          inbox_(inbox),
          owner_tally_(owner_tally),
          director_(director),
          handoff_(handoff),
          reset_(reset),
          sleeper_(sleeper) {}

    [[nodiscard]] Ex<void> reboot(bool cold);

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
    };

    struct Tally {
        infra::Tally reboots_settled{};
        infra::Tally reboot_drain_expiries{};
        infra::Tally reboot_commit_expiries{};
    };

    static constexpr std::chrono::nanoseconds kDrainBoundNs{5'000'000'000};
    static_assert(proto::kRebootCommitBound == kDrainBoundNs);

    void settle(bool cold);

    void settle_restart();

    [[nodiscard]] bool restart_due() const noexcept { return restart_due_; }

    void quiesced();

    [[nodiscard]] bool watch();

    void finish();

    [[nodiscard]] const std::optional<OwedReboot>& owed() const noexcept { return owed_; }

    [[nodiscard]] bool committing() const noexcept { return owed_ && owed_->commit.has_value(); }

    [[nodiscard]] const os::Deadline& due() const noexcept { return due_; }

    [[nodiscard]] proto::RebootSeq seq() const noexcept { return seq_; }

    [[nodiscard]] bool failed() const noexcept { return failed_; }

    [[nodiscard]] const Tally& tally() const noexcept { return tally_; }

private:
    bool order_refusable_(const proto::LinkOp::RebootNow& op) noexcept;
    bool repush_(const proto::LinkOp::RebootNow& op) noexcept;
    void settle_(bool cold, Tail tail);
    void commit_();

    const os::IClock& clock_;
    LinkTxChannel<SeatTag::Main>& inbox_;
    OwnerTally& owner_tally_;
    SaveStageDirector& director_;
    infra::OptRef<hal::IBootHandoff> handoff_{};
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
