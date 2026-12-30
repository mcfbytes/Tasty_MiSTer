// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "infra/prelude.h"
#include "infra/seat.h"
#include "proto/joy_bits.h"
#include "proto/link_frame.h"
#include "proto/link_pad_encoder.h"

namespace mister::proto::link {

class FramePadEncoder final : public ILinkPadEncoder {
    TASTY_SEAT_RESIDENT(RT);

public:
    FramePadEncoder(ILinkFrame& frame, const JoystickWire& wire) noexcept
        : frame_(frame),
          analog_word_(wire.analog_word) {}

    [[nodiscard]] Ex<void> digital(UioOp opcode, JoyMask map) override;
    [[nodiscard]] Ex<void> stick(UioOp opcode, AnalogIndex index, StickPos pos) override;
    [[nodiscard]] std::uint32_t link_words(UioOp opcode, bool follow_up) const noexcept override;

private:
    ILinkFrame& frame_;
    bool analog_word_;
};

}
