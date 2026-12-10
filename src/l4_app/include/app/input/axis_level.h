// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "infra/prelude.h"
#include "svc/input/abs_value.h"
#include "svc/input/axis_cal.h"
#include "svc/input/gun_range.h"
#include "svc/types.h"

namespace mister::app::input {

struct AxisLevel {
    std::int16_t v = 0;

    static const AxisLevel kFull;

    [[nodiscard]] static AxisLevel of(
        svc::input::AbsValue raw,
        const svc::input::AxisCal& cal
    ) noexcept;

    [[nodiscard]] static AxisLevel of(svc::input::AbsValue aim, svc::input::GunRange seen) noexcept;

    [[nodiscard]] static AxisLevel of_deadzone(svc::Deadzone zone) noexcept;

    [[nodiscard]] constexpr bool past(AxisLevel fraction) const noexcept {
        return (v < 0 ? -v : v) > fraction.v;
    }

    [[nodiscard]] constexpr bool centred() const noexcept { return v == 0; }

    [[nodiscard]] constexpr AxisLevel reversed() const noexcept {
        return AxisLevel{static_cast<std::int16_t>(-v)};
    }

    [[nodiscard]] constexpr AxisLevel halved() const noexcept {
        constexpr int kHalves = 2;
        return AxisLevel{static_cast<std::int16_t>(v / kHalves)};
    }

    [[nodiscard]] constexpr int as_thousandths() const noexcept { return v; }

    friend constexpr bool operator==(AxisLevel, AxisLevel) = default;
};

inline constexpr AxisLevel AxisLevel::kFull{1000};

}
