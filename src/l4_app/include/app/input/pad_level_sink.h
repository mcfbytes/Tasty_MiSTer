// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "proto/link/pad_ports.h"
#include "proto/pad_masks.h"
#include "proto/paddle_pos.h"
#include "proto/spinner_delta.h"
#include "proto/stick_pos.h"
#include "svc/types.h"

namespace mister::app::input {

class IPadLevelSink {
public:
    virtual ~IPadLevelSink() = default;

    [[nodiscard]] virtual bool emit(svc::PlayerIndex player, proto::PadMasks masks) noexcept = 0;

    [[nodiscard]] virtual bool release(svc::PlayerIndex player, svc::JoyMask tested) noexcept = 0;

    [[nodiscard]] virtual bool stick(
        svc::PlayerIndex player,
        proto::StickSide side,
        proto::StickPos pos
    ) noexcept = 0;

    [[nodiscard]] virtual bool paddle(svc::PlayerIndex player, proto::PaddlePos pos) noexcept = 0;

    [[nodiscard]] virtual bool spinner(
        svc::PlayerIndex player,
        proto::SpinnerDelta step
    ) noexcept = 0;

protected:
    IPadLevelSink() = default;
    IPadLevelSink(const IPadLevelSink&) = default;
    IPadLevelSink& operator=(const IPadLevelSink&) = default;
};

}
