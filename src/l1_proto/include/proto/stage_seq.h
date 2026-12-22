// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstdint>
#include <utility>

#include "hal/reg_field.h"
#include "hal/reg_word.h"
#include "infra/error.h"
#include "infra/listed_enum.h"
#include "infra/prelude.h"

namespace mister::proto {

enum class StageStatus : std::uint8_t {
    Busy = 0,
    Done = 1,
    BadTable = 2,
    BadRange = 3,
    Refused = 4
};
inline constexpr std::array kStageStatuses{
    StageStatus::Busy,
    StageStatus::Done,
    StageStatus::BadTable,
    StageStatus::BadRange,
    StageStatus::Refused
};

struct StageSeq {

    static constexpr hal::RegField<std::uint32_t> kInDone{8, 0x00FF'FFFF};
    static constexpr hal::RegField<std::uint32_t> kStatusInDone{0, 0xFF};
    std::uint32_t v = 0;

    [[nodiscard]] static constexpr StageSeq of_done(hal::RegWord done) noexcept {
        return StageSeq{kInDone.get(done).v};
    }

    [[nodiscard]] static constexpr StageStatus status_of_done(hal::RegWord done) noexcept {
        return infra::listed_enum_of(kStageStatuses, kStatusInDone.get(done))
            .value_or(StageStatus::BadTable);
    }

    [[nodiscard]] constexpr hal::RegWord done_with(StageStatus status) const noexcept {
        return hal::RegWord{kInDone.set(kStatusInDone.set(0, {std::to_underlying(status)}), {v})};
    }

    [[nodiscard]] constexpr bool posted() const noexcept { return v != 0; }

    [[nodiscard]] constexpr StageSeq next() const noexcept {
        const StageSeq n{(v + 1u) & kInDone.mask};
        return n.posted() ? n : StageSeq{1};
    }

    [[nodiscard]] constexpr hal::RegWord doorbell() const noexcept { return hal::RegWord{v}; }

    [[nodiscard]] constexpr Error refusal(Errc why, infra::ErrorSite at) const noexcept {
        return Error{why, at, v};
    }

    friend constexpr bool operator==(StageSeq, StageSeq) = default;
};

}
