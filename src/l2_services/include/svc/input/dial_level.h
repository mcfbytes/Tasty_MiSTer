// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cstdint>

#include "proto/paddle_pos.h"
#include "proto/spinner_travel.h"

namespace mister::svc::input {

struct DialLevel {
    std::int32_t v = 0;

    [[nodiscard]] constexpr DialLevel turned(
        proto::SpinnerTravel by,
        DialLevel top
    ) const noexcept {
        return DialLevel{std::clamp(proto::SpinnerTravel{v}.plus(by).v, std::int32_t{0}, top.v)};
    }

    [[nodiscard]] constexpr proto::PaddlePos on(proto::PaddlePos::Range range) const noexcept {
        return proto::PaddlePos::scaled(v, range);
    }

    friend constexpr bool operator==(DialLevel, DialLevel) = default;
};

static_assert(
    DialLevel{500}.turned(proto::SpinnerTravel{40}, DialLevel{511}) == DialLevel{511}
        && DialLevel{3}.turned(proto::SpinnerTravel{-4}, DialLevel{511}) == DialLevel{},
    "a level stops at either end"
);

}
