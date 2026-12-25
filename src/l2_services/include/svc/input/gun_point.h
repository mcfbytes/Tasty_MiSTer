// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "svc/input/abs_value.h"

namespace mister::svc::input {

struct GunPoint {
    AbsValue x{};
    AbsValue y{};
    bool trigger = false;

    [[nodiscard]] constexpr GunPoint joined(GunPoint other) const noexcept {
        return {
            .x = x == AbsValue{} ? other.x : x,
            .y = y == AbsValue{} ? other.y : y,
            .trigger = trigger || other.trigger
        };
    }

    [[nodiscard]] constexpr GunPoint aimed_at(GunPoint from) const noexcept {
        return {.x = from.x, .y = from.y, .trigger = trigger};
    }

    friend constexpr bool operator==(GunPoint, GunPoint) = default;
};

}
