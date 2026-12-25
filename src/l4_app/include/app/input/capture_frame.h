// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "app/input/axis_level.h"
#include "app/input/capture_arm.h"
#include "app/input/captured_chord.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "infra/xthread/telemetry.h"
#include "svc/input/gun_point.h"
#include "svc/types.h"

namespace mister::app::input {

struct FrameAxis {
    svc::EvdevCode code{};
    AxisLevel level{};
    friend constexpr bool operator==(FrameAxis, FrameAxis) = default;
};

enum class FrameState : std::uint8_t { Live, Lost };

struct CaptureFrame {
    static constexpr std::size_t kHeld = 16;
    static constexpr std::size_t kAxes = 6;
    CaptureToken token{};
    svc::KeyHash device{};
    FrameState state = FrameState::Live;

    infra::Tally presses{};
    svc::EvdevCode last_press{};
    std::array<svc::EvdevCode, kHeld> held{};

    std::array<std::optional<FrameAxis>, kAxes> axes{};

    std::optional<svc::input::GunPoint> aim{};

    std::optional<CapturedChord> chord{};

    svc::KeyHash touched{};

    [[nodiscard]] constexpr std::span<const std::optional<FrameAxis>> listed_axes() const noexcept {
        const auto end = std::ranges::find_if(axes, [](const auto& a) { return !a.has_value(); });
        return {axes.begin(), end};
    }

    [[nodiscard]] constexpr bool holds(svc::EvdevCode code) const noexcept {
        if (code.is_unset())
            return false;
        for (const svc::EvdevCode h : held) {
            if (h.is_unset())
                return false;
            if (h == code)
                return true;
        }
        return false;
    }
};

using CaptureFrameCell = xthread::Telemetry<CaptureFrame, SeatTag::Input>;

}
