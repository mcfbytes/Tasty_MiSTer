// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "hal/reg_word.h"
#include "proto/stage_seq.h"

namespace mister::proto {

struct StageDone {
    StageSeq seq{};
    StageStatus status = StageStatus::Busy;

    [[nodiscard]] static constexpr StageDone of(hal::RegWord w) noexcept {
        return StageDone{.seq = StageSeq::of_done(w), .status = StageSeq::status_of_done(w)};
    }

    [[nodiscard]] constexpr hal::RegWord word() const noexcept { return seq.done_with(status); }

    [[nodiscard]] constexpr StageStatus answers(StageSeq rung) const noexcept {
        return seq == rung ? status : StageStatus::Busy;
    }

    friend constexpr bool operator==(StageDone, StageDone) = default;
};

}
