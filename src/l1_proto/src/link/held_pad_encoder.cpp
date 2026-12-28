// SPDX-License-Identifier: GPL-3.0-or-later
#include "proto/link/held_pad_encoder.h"

#include <utility>

#include "infra/prelude.h"

namespace mister::proto::link {

Ex<void> HeldPadEncoder::digital(UioOp opcode, JoyMask map) {
    TASTY_SEAT_BODY(HeldPadEncoder);
    return hold_(PadLevels::Reg{opcode, 0}, PadWord::of(map));
}

Ex<void> HeldPadEncoder::stick(UioOp opcode, AnalogIndex index, StickPos pos) {
    TASTY_SEAT_BODY(HeldPadEncoder);
    return hold_(PadLevels::Reg::of(opcode, index), PadWord::of(pos));
}

std::uint32_t HeldPadEncoder::link_words(UioOp, bool) const noexcept {
    TASTY_SEAT_BODY(HeldPadEncoder);
    return 0;
}

Ex<void> HeldPadEncoder::release(ILinkPadEncoder& to, const JoystickWire& wire) const {
    TASTY_SEAT_BODY(HeldPadEncoder);
    Ex<void> first{};
    for (std::size_t i = 0; i < PadLevels::kCount; ++i) {
        const PadLevels::Slot level = PadLevels::slot_at(i);
        if (!PadLevels::is_digital(level) && !wire.analog_capable)
            continue;
        if (auto r = want_.replay(level, to); !r && first)
            first = r;
    }
    return first;
}

Ex<void> HeldPadEncoder::hold_(PadLevels::Reg reg, PadWord word) {
    const PadLevels::Slot s = PadLevels::level_of(reg.opcode, reg.index);
    if (!PadLevels::is_level(s))
        return std::unexpected(proto::word(reg.opcode).refusal(Errc::fpga_not_ready, ERR_SITE()));
    want_.put(s, word);
    ++held_;
    return {};
}

}
