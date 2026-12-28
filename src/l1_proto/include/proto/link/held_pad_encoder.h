// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "infra/prelude.h"
#include "infra/seat.h"
#include "proto/joy_bits.h"
#include "proto/link_pad_encoder.h"
#include "proto/link/pad_levels.h"

namespace mister::proto::link {

class HeldPadEncoder final : public ILinkPadEncoder {
    TASTY_SEAT_RESIDENT(RT);

public:
    [[nodiscard]] Ex<void> digital(UioOp opcode, JoyMask map) override;
    [[nodiscard]] Ex<void> stick(UioOp opcode, AnalogIndex index, StickPos pos) override;

    [[nodiscard]] std::uint32_t link_words(UioOp opcode, bool follow_up) const noexcept override;

    [[nodiscard]] Ex<void> release(ILinkPadEncoder& to, const JoystickWire& wire) const;

    [[nodiscard]] std::uint32_t held() const noexcept { return held_; }

private:
    [[nodiscard]] Ex<void> hold_(PadLevels::Reg reg, PadWord word);

    PadLevels want_{};
    std::uint32_t held_ = 0;
};

}
