// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstdint>

#include "infra/error.h"
#include "infra/indexed_array.h"
#include "infra/prelude.h"
#include "proto/joy_bits.h"
#include "proto/link/pad_ports.h"
#include "proto/link_pad_encoder.h"
#include "proto/pad_masks.h"
#include "proto/paddle_pos.h"
#include "proto/spinner_delta.h"
#include "proto/stick_pos.h"
#include "proto/types.h"
#include "infra/seat.h"

namespace mister::proto::link {

class JoystickPort {
    TASTY_SEAT_RESIDENT(RT);

public:
    static constexpr std::uint8_t kMaxPorts = kPadPorts;
    static constexpr std::array<UioOp, kMaxPorts> kDigitalOpcode = kPadDigitalOpcode;

    static constexpr std::uint32_t kMaxDigitalPushWords = 3 + 4;

    void configure(const JoystickWire& w) noexcept { wire_ = w; }

    const JoystickWire& wire() const noexcept { return wire_; }

    void set_joyswap(bool on) noexcept { wire_.joyswap = on; }

    [[nodiscard]] Ex<void> push_digital(
        ILinkPadEncoder& pads,
        PlayerIndex player,
        JoyMask map,
        bool new_dir
    );

    [[nodiscard]] Ex<void> push_analog_l(ILinkPadEncoder& pads, AnalogIndex index, StickPos pos);

    [[nodiscard]] Ex<void> push_stick(
        ILinkPadEncoder& pads,
        PlayerIndex player,
        StickSide side,
        StickPos pos
    );

    [[nodiscard]] Ex<void> push_paddle(ILinkPadEncoder& pads, PlayerIndex player, PaddlePos pos);

    [[nodiscard]] Ex<void> push_spinner(
        ILinkPadEncoder& pads,
        PlayerIndex player,
        SpinnerDelta step
    );

    [[nodiscard]] Ex<bool> submit(ILinkPadEncoder& pads, PlayerIndex player, PadMasks masks);

    [[nodiscard]] Ex<bool> release(ILinkPadEncoder& pads, PlayerIndex player, JoyMask composed);

    JoyMask previous(PlayerIndex player) const noexcept {
        if (const auto mask = prev_.find(player))
            return *mask;
        return JoyMask{};
    }

    void reset_edges() noexcept {
        for (JoyMask& m : prev_)
            m = JoyMask{};
    }

    static constexpr AnalogIndex stick_index(PlayerIndex p) noexcept {
        return AnalogIndex::stick(p);
    }

    static constexpr AnalogIndex paddle_index(PlayerIndex p) noexcept {
        return AnalogIndex::paddle(p);
    }

    static constexpr AnalogIndex spinner_index(PlayerIndex p) noexcept {
        return AnalogIndex::spinner(p);
    }

    PlayerIndex wire_port(PlayerIndex player) const noexcept {
        return wire_.joyswap ? player.joyswapped() : player;
    }

    static constexpr UioOp digital_opcode(PlayerIndex port) noexcept {
        return link::digital_opcode(port);
    }

private:
    AnalogIndex swapped(AnalogIndex index) const noexcept {
        return wire_.joyswap ? index.joyswapped() : index;
    }

    [[nodiscard]] Ex<void> push_analog(
        ILinkPadEncoder& pads,
        UioOp opcode,
        AnalogIndex index,
        StickPos pos
    );

    JoystickWire wire_{};

    infra::IndexedArray<JoyMask, kMaxPorts, PlayerIndex> prev_{};
};

}
