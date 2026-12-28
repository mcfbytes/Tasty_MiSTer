// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/input/input_emitter.h"

#include <utility>

#include "infra/prelude.h"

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
    release_held_(framed_, frame);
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

void InputEmitter::release_held_(proto::ILinkPadEncoder& to, proto::ILinkFrame& frame) noexcept {
    framed_.over(frame);
    (void)held_->release(to, joy_.wire());
    framed_.clear_frame();
    held_.reset();
}

std::uint32_t InputEmitter::pad_facts_held() const noexcept {
    return held_ ? held_->held() : 0u;
}

std::uint32_t InputEmitter::link_words_bound(PlayerIndex player) const noexcept {
    const proto::JoystickWire& w = joy_.wire();
    const bool follow_up = w.analog_capable && w.translates();
    return route().link_words(
        proto::link::JoystickPort::digital_opcode(joy_.wire_port(player)),
        follow_up
    );
}

Ex<bool> InputEmitter::submit(proto::ILinkFrame& frame, PlayerIndex player, proto::PadMasks masks) {
    framed_.over(frame);
    Ex<bool> sent = joy_.submit(route(), player, masks);
    framed_.clear_frame();
    return sent;
}

Ex<bool> InputEmitter::release(proto::ILinkFrame& frame, PlayerIndex player, JoyMask composed) {
    framed_.over(frame);
    Ex<bool> sent = joy_.release(route(), player, composed);
    framed_.clear_frame();
    return sent;
}

Ex<void> InputEmitter::push_stick(
    proto::ILinkFrame& frame,
    PlayerIndex player,
    proto::StickSide side,
    proto::StickPos pos
) {
    framed_.over(frame);
    Ex<void> sent = joy_.push_stick(route(), player, side, pos);
    framed_.clear_frame();
    return sent;
}

Ex<void> InputEmitter::push_paddle(
    proto::ILinkFrame& frame,
    PlayerIndex player,
    proto::PaddlePos pos
) {
    framed_.over(frame);
    Ex<void> sent = joy_.push_paddle(route(), player, pos);
    framed_.clear_frame();
    return sent;
}

Ex<void> InputEmitter::push_spinner(
    proto::ILinkFrame& frame,
    PlayerIndex player,
    proto::SpinnerDelta step
) {
    framed_.over(frame);
    Ex<void> sent = joy_.push_spinner(route(), player, step);
    framed_.clear_frame();
    return sent;
}

}
