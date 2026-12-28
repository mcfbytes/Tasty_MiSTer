// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <concepts>
#include <utility>

#include "app/link_op_facts.h"
#include "proto/link/pad_ports.h"
#include "proto/link_op.h"

namespace mister::app {

struct LinkOpPadRoutes {
    template <class A>
    static constexpr bool routed = pad_for(A::kKind) != Pad::None;
};

template <class S>
concept LinkOpPadSink = requires(S& s, const proto::LinkOp& m) {
    { s.on(std::declval<const proto::LinkOp::JoyEmit&>()) } -> std::same_as<bool>;
    { s.on(std::declval<const proto::LinkOp::JoyRelease&>()) } -> std::same_as<bool>;
    { s.on(std::declval<const proto::LinkOp::JoyStick&>()) } -> std::same_as<bool>;
    { s.on(std::declval<const proto::LinkOp::JoyPaddle&>()) } -> std::same_as<bool>;
    { s.on(std::declval<const proto::LinkOp::JoySpinner&>()) } -> std::same_as<bool>;
    { s.misrouted(m) } -> std::same_as<bool>;
};

struct LinkOpJoyPort {
    using Result = bool;

    static constexpr proto::PlayerIndex kPortLimit{proto::link::kPadPorts};

    static bool joy_port(proto::PlayerIndex player) noexcept { return player < kPortLimit; }

    bool on(const proto::LinkOp::JoyEmit& a) const noexcept { return joy_port(a.player); }

    bool on(const proto::LinkOp::JoyRelease& a) const noexcept { return joy_port(a.player); }

    bool on(const proto::LinkOp::JoyStick& a) const noexcept { return joy_port(a.player); }

    bool on(const proto::LinkOp::JoyPaddle& a) const noexcept { return joy_port(a.player); }

    bool on(const proto::LinkOp::JoySpinner& a) const noexcept { return joy_port(a.player); }

    bool misrouted(const proto::LinkOp&) const noexcept { return false; }
};

static_assert(LinkOpPadSink<LinkOpJoyPort>);

}
