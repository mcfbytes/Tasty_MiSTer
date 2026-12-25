// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "app/types.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/telemetry.h"
#include "svc/types.h"

namespace mister::app::input {

enum class CaptureMode : std::uint8_t {
    OneHit,
    Stream,
    OneKey,
    Define,
    DefineCore,
    Guns,
    Chord,
};

[[nodiscard]] constexpr bool answers_once(CaptureMode mode) noexcept {
    return mode != CaptureMode::Stream && mode != CaptureMode::Guns && mode != CaptureMode::Chord;
}

struct CaptureArm {
    CaptureToken token{};
    bool armed = false;
    CaptureMode mode = CaptureMode::OneHit;

    svc::KeyHash device{};
};

using CaptureArmCell = xthread::Telemetry<CaptureArm, SeatTag::Ui>;

}
