// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/input/input_emitter.h"

#include <utility>

#include "infra/prelude.h"
#include "proto/link/frame_pad_encoder.h"

namespace mister::svc::input {

static_assert(
    kMaxPlayers <= proto::link::JoystickPort::kMaxPorts,
    "svc::kMaxPlayers exceeds the UIO_JOYSTICK port space (NUMPLAYERS)"
);

void InputEmitter::hold_pads() noexcept {
    held_.emplace();
    relay_.reset();
}

void InputEmitter::bind_pads(proto::ILinkFrame& frame) noexcept {
    if (!held_)
        hold_pads();
    proto::link::FramePadEncoder link{frame, joy_.wire()};
    (void)held_->release(link, joy_.wire());
    held_.reset();
}

void InputEmitter::bind_relay(proto::BuildGeneration gen) noexcept {
    held_.reset();
    relay_.emplace(gen, gated_, relay_seq_);
}

void InputEmitter::gate_pads(bool gated) noexcept {
    gated_ = gated;
    if (relay_)
        relay_->gate(gated);
}

std::optional<proto::link::PadRelay> InputEmitter::take_relay() noexcept {
    if (!relay_)
        return std::nullopt;
    std::optional<proto::link::PadRelay> moved = relay_->take_moved();
    if (moved)
        relay_seq_ = moved->seq;
    return moved;
}

std::uint32_t InputEmitter::pad_facts_held() const noexcept {
    return held_ ? held_->held() : 0u;
}

std::uint32_t InputEmitter::link_words_bound(PlayerIndex player) const noexcept {
    const proto::JoystickWire& w = joy_.wire();
    const bool follow_up = w.analog_capable && w.translates();
    const proto::UioOp op = proto::link::JoystickPort::digital_opcode(joy_.wire_port(player));
    if (relay_)
        return relay_->link_words(op, follow_up);
    if (held_)
        return held_->link_words(op, follow_up);
    return proto::link::JoystickPort::kMaxDigitalPushWords;
}

Ex<bool> InputEmitter::submit(proto::ILinkFrame& frame, PlayerIndex player, proto::PadMasks masks) {
    proto::link::FramePadEncoder link{frame, joy_.wire()};
    return joy_.submit(route_(link), player, masks);
}

Ex<bool> InputEmitter::release(proto::ILinkFrame& frame, PlayerIndex player, JoyMask composed) {
    proto::link::FramePadEncoder link{frame, joy_.wire()};
    return joy_.release(route_(link), player, composed);
}

Ex<void> InputEmitter::push_stick(
    proto::ILinkFrame& frame,
    PlayerIndex player,
    proto::StickSide side,
    proto::StickPos pos
) {
    proto::link::FramePadEncoder link{frame, joy_.wire()};
    return joy_.push_stick(route_(link), player, side, pos);
}

Ex<void> InputEmitter::push_paddle(
    proto::ILinkFrame& frame,
    PlayerIndex player,
    proto::PaddlePos pos
) {
    proto::link::FramePadEncoder link{frame, joy_.wire()};
    return joy_.push_paddle(route_(link), player, pos);
}

Ex<void> InputEmitter::push_spinner(
    proto::ILinkFrame& frame,
    PlayerIndex player,
    proto::SpinnerDelta step
) {
    proto::link::FramePadEncoder link{frame, joy_.wire()};
    return joy_.push_spinner(route_(link), player, step);
}

}
