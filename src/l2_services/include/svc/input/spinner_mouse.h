// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "infra/seat.h"
#include "proto/paddle_pos.h"
#include "proto/types.h"
#include "svc/input/dial_report.h"
#include "svc/input/engine_types.h"
#include "svc/input/pointer_rules.h"
#include "svc/input/spinner_rest.h"
#include "svc/types.h"

namespace mister::svc::input {

inline constexpr EvdevCode kDialButton{0x120};

class SpinnerMouse {
    TASTY_SEAT_EXEMPT(component);

public:
    void set_rules(PointerRules rules) noexcept { rules_ = rules; }

    [[nodiscard]] std::optional<bool> button_edge(proto::MouseButtons now) noexcept {
        const bool down = now != proto::MouseButtons{};
        if (down == down_)
            return std::nullopt;
        down_ = down;
        return down;
    }

    [[nodiscard]] DialReport turn(MouseMotion motion, SpinnerPrediv prediv) noexcept {
        const SpinnerThrottle::Cut cut = spinner_cut(
            rules_.spinner_throttle,
            SpinnerTurn{spinner_travel(rules_.spinner_axis, motion), prediv, rest_}
        );
        rest_ = cut.rest;
        if (cut.step.none())
            return DialReport{};
        level_ = level_.turned(cut.step);
        return DialReport{}.with_spin(cut.step).with_paddle(level_);
    }

private:
    PointerRules rules_{};
    SpinnerRest rest_{};
    proto::PaddlePos level_{};
    bool down_ = false;
};

}
