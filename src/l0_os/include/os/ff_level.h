// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <linux/input.h>

#include <cstdint>

#include "infra/percent.h"
#include "infra/seat.h"
#include "os/ff_strength.h"

namespace mister::os {

class FfLevel {
    TASTY_SEAT_EXEMPT(component);

public:
    static const FfLevel kFull;

    constexpr FfLevel() noexcept = default;

    [[nodiscard]] static constexpr FfLevel of(infra::Percent share) noexcept;

    [[nodiscard]] static constexpr FfLevel twice(FfStrength strength) noexcept {
        return FfLevel{static_cast<std::uint16_t>(strength.to_kernel() * 2)};
    }

    constexpr void saturate(ff_condition_effect& c) const noexcept {
        c.right_saturation = v;
        c.left_saturation = v;
    }

    [[nodiscard]] constexpr input_event autocentre_event() const noexcept {
        input_event e{};
        e.type = EV_FF;
        e.code = FF_AUTOCENTER;
        e.value = v;
        return e;
    }

    friend constexpr bool operator==(FfLevel, FfLevel) = default;

private:
    constexpr explicit FfLevel(std::uint16_t level) noexcept : v(level) {}

    std::uint16_t v = 0;
};

inline constexpr FfLevel FfLevel::kFull{0xFFFF};

constexpr FfLevel FfLevel::of(infra::Percent share) noexcept {
    return FfLevel{share.part_of(kFull.v)};
}

static_assert(sizeof(FfLevel) == 2);

}
