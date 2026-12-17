// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cstdint>
#include <limits>

#include "infra/prelude.h"
#include "proto/spinner_travel.h"
#include "svc/input/engine_types.h"
#include "svc/input/spinner_rest.h"
#include "svc/types.h"

namespace mister::svc {
class ConfigSnapshot;
}

namespace mister::svc::input {

enum class SpinnerAxis : std::uint8_t { X = 0, Y = 1, Wheel = 2 };

[[nodiscard]] constexpr proto::SpinnerTravel spinner_travel(
    SpinnerAxis axis,
    MouseMotion motion
) noexcept {
    switch (axis) {
        case SpinnerAxis::X:
            return proto::SpinnerTravel{motion.dx};
        case SpinnerAxis::Y:
            return proto::SpinnerTravel{-motion.dy};
        case SpinnerAxis::Wheel:
            return proto::SpinnerTravel{-motion.wheel};
    }
    return proto::SpinnerTravel{};
}

struct SpinnerThrottle {
    std::int32_t v = 0;
    static const SpinnerThrottle kDefault;

    struct Cut {
        proto::SpinnerTravel step{};
        SpinnerRest rest{};
        friend constexpr bool operator==(const Cut&, const Cut&) = default;
    };

    [[nodiscard]] constexpr bool reversed() const noexcept { return v < 0; }

    friend constexpr bool operator==(SpinnerThrottle, SpinnerThrottle) = default;
};

inline constexpr SpinnerThrottle SpinnerThrottle::kDefault{100};

struct SpinnerTurn {
    proto::SpinnerTravel turned{};
    SpinnerPrediv prediv{};
    SpinnerRest rest{};
};

[[nodiscard]] constexpr SpinnerThrottle::Cut spinner_cut(
    SpinnerThrottle throttle,
    const SpinnerTurn& turn
) noexcept {
    const std::int64_t magnitude = throttle.v == 0 ? SpinnerThrottle::kDefault.v
        : throttle.v < 0                           ? -std::int64_t{throttle.v}
                                                   : throttle.v;
    const std::int64_t divisor = magnitude * std::max<std::int64_t>(turn.prediv.v, 1);
    const std::int64_t acc = std::int64_t{turn.rest.v}
        + std::int64_t{turn.turned.v} * kRestPerCount.v;
    const std::int64_t whole = acc / divisor;
    const std::int64_t held = acc - whole * divisor;
    const std::int64_t step = std::clamp<std::int64_t>(
        throttle.reversed() ? -whole : whole,
        std::numeric_limits<std::int32_t>::min(),
        std::numeric_limits<std::int32_t>::max()
    );
    return SpinnerThrottle::Cut{
        proto::SpinnerTravel{static_cast<std::int32_t>(step)},
        SpinnerRest{static_cast<std::int32_t>(held)}
    };
}

static_assert(
    spinner_cut(
        SpinnerThrottle{},
        SpinnerTurn{proto::SpinnerTravel{3}, SpinnerPrediv{1}, SpinnerRest{}}
    ) == SpinnerThrottle::Cut{proto::SpinnerTravel{3}, SpinnerRest{}},
    "the key's 0 passes each count through whole"
);
static_assert(
    spinner_cut(
        SpinnerThrottle{-200},
        SpinnerTurn{proto::SpinnerTravel{5}, SpinnerPrediv{1}, SpinnerRest{}}
    ) == SpinnerThrottle::Cut{proto::SpinnerTravel{-2}, SpinnerRest{100}},
    "a negative throttle reverses the step; the rest keeps the device's sign"
);

struct PointerRules {
    MouseThrottle throttle{};
    bool sniper = false;
    SpinnerAxis spinner_axis = SpinnerAxis::X;
    SpinnerThrottle spinner_throttle{};
    friend constexpr bool operator==(const PointerRules&, const PointerRules&) = default;
};

[[nodiscard]] PointerRules parse_pointer_rules(const ConfigSnapshot& cfg) noexcept;

}
