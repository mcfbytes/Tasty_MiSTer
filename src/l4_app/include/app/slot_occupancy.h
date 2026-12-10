// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <type_traits>

#include "app/slot_holding.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/telemetry.h"
#include "proto/types.h"

namespace mister::app {

struct SlotOccupancy {
    TASTY_SEAT_EXEMPT(const_shared);
    static constexpr std::size_t kMaxSlots = 16;
    proto::BindGeneration conf_gen{};
    std::array<std::optional<SlotHolding>, kMaxSlots> slots{};

    [[nodiscard]] infra::OptRef<const SlotHolding> holding(proto::FileRowId row) const noexcept {
        for (const std::optional<SlotHolding>& s : slots) {
            if (!s)
                break;
            if (s->row == row)
                return infra::OptRef<const SlotHolding>{*s};
        }
        return std::nullopt;
    }

    [[nodiscard]] SlotOccupancy with(const SlotHolding& held) const noexcept {
        SlotOccupancy out = *this;
        for (std::optional<SlotHolding>& s : out.slots) {
            if (!s)
                break;
            if (s->row == held.row) {
                s = held;
                break;
            }
        }
        return out;
    }
};

static_assert(std::is_trivially_copyable_v<SlotOccupancy>);

using SlotOccupancyCell = xthread::Telemetry<SlotOccupancy, SeatTag::Main>;

}
