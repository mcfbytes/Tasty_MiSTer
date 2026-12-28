// SPDX-License-Identifier: GPL-3.0-or-later
#include "infra/prelude.h"
#include "proto/link/joystick_port.h"
#include "proto/uio_opcodes.h"

namespace mister::proto::link {

namespace {

constexpr JoyMask kDirections = kJoyMove;

std::unexpected<Error> bad_player(PlayerIndex player, infra::ErrorSite site) noexcept {
    return std::unexpected(player.refusal(Errc::slot_range, site));
}

}

Ex<void> JoystickPort::push_digital(
    ILinkPadEncoder& pads,
    PlayerIndex player,
    JoyMask map,
    bool new_dir
) {
    if (!prev_.find(player))
        return bad_player(player, ERR_SITE());

    const UioOp opcode = digital_opcode(wire_port(player));

    if (auto e = pads.digital(opcode, map); !e)
        return e;

    if (wire_.translates() && new_dir) {
        const std::uint8_t x = map.any(kJoyLeft) ? 0x80 : (map.any(kJoyRight) ? 0x7F : 0);
        const std::uint8_t y = map.any(kJoyUp) ? 0x80 : (map.any(kJoyDown) ? 0x7F : 0);
        return push_analog_l(pads, stick_index(player), StickPos{x, y});
    }
    return {};
}

Ex<void> JoystickPort::push_analog(
    ILinkPadEncoder& pads,
    UioOp opcode,
    AnalogIndex index,
    StickPos pos
) {

    if (!wire_.analog_capable)
        return {};

    return pads.stick(opcode, swapped(index), pos);
}

Ex<void> JoystickPort::push_analog_l(ILinkPadEncoder& pads, AnalogIndex index, StickPos pos) {
    return push_analog(pads, UioOp::Astick, index, pos);
}

Ex<void> JoystickPort::push_stick(
    ILinkPadEncoder& pads,
    PlayerIndex player,
    StickSide side,
    StickPos pos
) {
    if (!prev_.find(player))
        return bad_player(player, ERR_SITE());
    return push_analog(pads, stick_opcode(side), stick_index(player), pos);
}

Ex<void> JoystickPort::push_paddle(ILinkPadEncoder& pads, PlayerIndex player, PaddlePos pos) {
    if (!prev_.find(player))
        return bad_player(player, ERR_SITE());
    return push_analog(pads, UioOp::Astick, paddle_index(player), pos.stick());
}

Ex<void> JoystickPort::push_spinner(ILinkPadEncoder& pads, PlayerIndex player, SpinnerDelta step) {
    if (!prev_.find(player))
        return bad_player(player, ERR_SITE());

    return push_analog(pads, UioOp::Astick, spinner_index(player), step.stick());
}

Ex<bool> JoystickPort::submit(ILinkPadEncoder& pads, PlayerIndex player, PadMasks masks) {
    if (!prev_.find(player))
        return bad_player(player, ERR_SITE());
    const JoyMask composed = masks.composed();

    const bool new_dir = composed.with(prev_[player]).any(kDirections);

    if (composed == prev_[player])
        return false;

    if (auto e = push_digital(pads, player, composed, new_dir); !e) {
        return std::unexpected(e.error());
    }
    prev_[player] = composed;
    return true;
}

Ex<bool> JoystickPort::release(ILinkPadEncoder& pads, PlayerIndex player, JoyMask composed) {
    if (!prev_.find(player))
        return bad_player(player, ERR_SITE());

    if (composed == JoyMask{})
        return false;
    if (auto e = push_digital(pads, player, JoyMask{0}, true); !e) {
        return std::unexpected(e.error());
    }
    return true;
}

}
