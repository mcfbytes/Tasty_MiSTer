// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>

#include "infra/error.h"
#include "infra/prelude.h"
#include "proto/build_generation.h"
#include "proto/link/frame_pad_encoder.h"
#include "proto/link/held_pad_encoder.h"
#include "proto/link/joystick_port.h"
#include "proto/link/pad_relay.h"
#include "proto/link/relay_pad_encoder.h"
#include "proto/link_frame.h"
#include "proto/paddle_pos.h"
#include "proto/spinner_delta.h"
#include "svc/types.h"
#include "infra/seat.h"
#include "infra/tally.h"

namespace mister::svc::input {

class InputEmitter {
    TASTY_SEAT_RESIDENT(RT);

public:
    InputEmitter() noexcept = default;

    InputEmitter(const InputEmitter&) = delete;
    InputEmitter& operator=(const InputEmitter&) = delete;

    proto::link::JoystickPort& joysticks() noexcept { return joy_; }

    const proto::link::JoystickPort& joysticks() const noexcept { return joy_; }

    void hold_pads() noexcept;

    void bind_pads(proto::ILinkFrame& frame) noexcept;

    void bind_relay(proto::BuildGeneration gen) noexcept;

    [[nodiscard]] bool pads_relayed() const noexcept { return relay_.has_value(); }

    [[nodiscard]] bool pads_held() const noexcept { return held_.has_value(); }

    void gate_pads(bool gated) noexcept;

    [[nodiscard]] std::optional<proto::link::PadRelay> take_relay() noexcept;

    [[nodiscard]] std::uint32_t pad_facts_held() const noexcept;

    [[nodiscard]] std::uint32_t link_words_bound(PlayerIndex player) const noexcept;

    [[nodiscard]] Ex<bool> submit(
        proto::ILinkFrame& frame,
        PlayerIndex player,
        proto::PadMasks masks
    );
    [[nodiscard]] Ex<bool> release(proto::ILinkFrame& frame, PlayerIndex player, JoyMask composed);

    [[nodiscard]] Ex<void> push_stick(
        proto::ILinkFrame& frame,
        PlayerIndex player,
        proto::StickSide side,
        proto::StickPos pos
    );

    [[nodiscard]] Ex<void> push_paddle(
        proto::ILinkFrame& frame,
        PlayerIndex player,
        proto::PaddlePos pos
    );
    [[nodiscard]] Ex<void> push_spinner(
        proto::ILinkFrame& frame,
        PlayerIndex player,
        proto::SpinnerDelta step
    );

private:
    friend struct InputEmitterTestAccess;

    [[nodiscard]] proto::ILinkPadEncoder& route() noexcept {
        if (relay_)
            return *relay_;
        if (held_)
            return *held_;
        return framed_;
    }

    [[nodiscard]] const proto::ILinkPadEncoder& route() const noexcept {
        if (relay_)
            return *relay_;
        if (held_)
            return *held_;
        return framed_;
    }

    void release_held_(proto::ILinkPadEncoder& to, proto::ILinkFrame& frame) noexcept;

    proto::link::JoystickPort joy_{};

    proto::link::FramePadEncoder framed_{joy_};
    std::optional<proto::link::HeldPadEncoder> held_{};

    std::optional<proto::link::RelayPadEncoder> relay_{};
    bool gated_ = false;
    infra::Tally relay_seq_{};
};

}
