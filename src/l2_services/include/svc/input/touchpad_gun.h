// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>

#include "infra/prelude.h"
#include "infra/seat.h"
#include "svc/input/abs_value.h"
#include "svc/input/analog_xy.h"
#include "svc/input/axis_cal.h"
#include "svc/types.h"

namespace mister::svc::input {

struct TouchpadGun {

    struct Brief {
        bool on = false;
        bool osd_up = false;
    };

    Brief brief{};
    bool touched = false;

    [[nodiscard]] constexpr bool aims() const noexcept { return brief.on && !brief.osd_up; }

    [[nodiscard]] static constexpr AxisCal range_of(AnalogXy::Axis axis) noexcept {
        constexpr AxisCal kAcross{.min = AbsValue{200}, .max = AbsValue{1720}};
        constexpr AxisCal kDown{.min = AbsValue{300}, .max = AbsValue{850}};
        return axis == AnalogXy::Axis::X ? kAcross : kDown;
    }
};

class TouchpadGuns {
    TASTY_SEAT_RESIDENT(Input);

public:
    [[nodiscard]] bool holds(KeyHash pad) const noexcept {
        return pad.is_bound() && std::ranges::find(pads_, pad) != pads_.end();
    }

    bool toggle(KeyHash pad) noexcept {
        TASTY_SEAT_BODY(TouchpadGuns);
        const bool was = holds(pad);
        const auto at = std::ranges::find(pads_, was ? pad : KeyHash{});
        if (at == pads_.end() || !pad.is_bound())
            return false;
        *at = was ? KeyHash{} : pad;
        return !was;
    }

private:
    std::array<KeyHash, kMaxPlayers> pads_{};
};

}
