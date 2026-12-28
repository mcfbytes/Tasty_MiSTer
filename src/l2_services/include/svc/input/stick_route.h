// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <linux/input.h>

#include <initializer_list>
#include <optional>

#include "infra/prelude.h"
#include "infra/seat.h"
#include "svc/input/analog_xy.h"
#include "svc/input/packed_keys.h"
#include "svc/input/stick_index.h"
#include "svc/input/sys_button.h"

namespace mister::svc::input {

struct StickAxis {
    StickIndex stick;
    AnalogXy::Axis axis = AnalogXy::Axis::X;
};

class StickRoute {
    TASTY_SEAT_EXEMPT(component);

public:
    constexpr StickRoute() noexcept = default;

    [[nodiscard]] static constexpr StickRoute of(const SysWords& w) noexcept {
        if (names_no_stick(w))
            return StickRoute{};
        StickRoute route{};
        route.x_ = pair_of(
            {.main = w[kSysBtnAxisX], .first = w[kSysBtnAxis1X], .second = w[kSysBtnAxis2X]}
        );
        route.y_ = pair_of(
            {.main = w[kSysBtnAxisY], .first = w[kSysBtnAxis1Y], .second = w[kSysBtnAxis2Y]}
        );
        return route;
    }

    [[nodiscard]] constexpr std::optional<StickAxis> of_code(EvdevCode code) const noexcept {
        if (x_.left == code)
            return StickAxis{kLeftStick, AnalogXy::Axis::X};
        if (y_.left == code)
            return StickAxis{kLeftStick, AnalogXy::Axis::Y};
        if (x_.right == code)
            return StickAxis{kRightStick, AnalogXy::Axis::X};
        if (y_.right == code)
            return StickAxis{kRightStick, AnalogXy::Axis::Y};
        return std::nullopt;
    }

private:
    struct Pair {
        std::optional<EvdevCode> left;
        std::optional<EvdevCode> right;
    };

    struct Words {
        PackedKeys main{};
        PackedKeys first{};
        PackedKeys second{};
    };

    [[nodiscard]] static constexpr bool names_no_stick(const SysWords& w) noexcept {
        for (const SysButton word :
             {kSysBtnAxis1X,
              kSysBtnAxis1Y,
              kSysBtnAxis2X,
              kSysBtnAxis2Y,
              kSysBtnAxisX,
              kSysBtnAxisY})
            if (w[word] != PackedKeys{})
                return false;
        return true;
    }

    [[nodiscard]] static constexpr Pair pair_of(const Words& w) noexcept {
        const PackedKeys lead = w.main == PackedKeys{} ? w.first : w.main;
        Pair out{std::nullopt, std::nullopt};
        if (!lead.is_axis())
            return out;
        if (lead == w.first)
            out = Pair{w.first.lo, axis_code(w.second)};
        if (lead == w.second)
            out = Pair{w.second.lo, axis_code(w.first)};
        return out;
    }

    [[nodiscard]] static constexpr std::optional<EvdevCode> axis_code(PackedKeys word) noexcept {
        return word.is_axis() ? std::optional<EvdevCode>{word.lo} : std::nullopt;
    }

    Pair x_{.left = EvdevCode{ABS_X}, .right = EvdevCode{ABS_RX}};
    Pair y_{.left = EvdevCode{ABS_Y}, .right = EvdevCode{ABS_RY}};
};

}
