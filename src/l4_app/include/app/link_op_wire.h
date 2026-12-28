// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <concepts>
#include <utility>

#include "app/link_encoder.h"
#include "app/link_op_ctx.h"
#include "app/link_op_facts.h"
#include "app/wire_ctx.h"
#include "infra/message_sum.h"
#include "proto/link_op.h"

namespace mister::app {

template <OpTarget... Ts>
struct LinkOpRoutes {
    template <class A>
    static constexpr bool routed = ((kLinkOpFacts[infra::ordinal(A::kKind)].target == Ts) || ...);
};

template <class S>
concept LinkOpWireSink = std::same_as<typename S::Result, ILinkEncoder::Outcome>
    && requires(S& s, const proto::LinkOp& m, const LinkOpCtx& c, const WireCtx& w) {
           {
               s.on(std::declval<const proto::LinkOp::HoldReset&>(), c, w)
           } -> std::same_as<ILinkEncoder::Outcome>;
           {
               s.on(std::declval<const proto::LinkOp::ReleaseReset&>(), c, w)
           } -> std::same_as<ILinkEncoder::Outcome>;
           {
               s.on(std::declval<const proto::LinkOp::WriteStatus&>(), c, w)
           } -> std::same_as<ILinkEncoder::Outcome>;
           {
               s.on(std::declval<const proto::LinkOp::OsdFlush&>(), c, w)
           } -> std::same_as<ILinkEncoder::Outcome>;
           {
               s.on(std::declval<const proto::LinkOp::JoyEmit&>(), c, w)
           } -> std::same_as<ILinkEncoder::Outcome>;
           {
               s.on(std::declval<const proto::LinkOp::SendRtc&>(), c, w)
           } -> std::same_as<ILinkEncoder::Outcome>;
           {
               s.on(std::declval<const proto::LinkOp::BlockAnswer&>(), c, w)
           } -> std::same_as<ILinkEncoder::Outcome>;
           {
               s.on(std::declval<const proto::LinkOp::BindJoy&>(), c, w)
           } -> std::same_as<ILinkEncoder::Outcome>;
           {
               s.on(std::declval<const proto::LinkOp::JoyRelease&>(), c, w)
           } -> std::same_as<ILinkEncoder::Outcome>;
           {
               s.on(std::declval<const proto::LinkOp::JoyStick&>(), c, w)
           } -> std::same_as<ILinkEncoder::Outcome>;
           {
               s.on(std::declval<const proto::LinkOp::JoyPaddle&>(), c, w)
           } -> std::same_as<ILinkEncoder::Outcome>;
           {
               s.on(std::declval<const proto::LinkOp::JoySpinner&>(), c, w)
           } -> std::same_as<ILinkEncoder::Outcome>;
           {
               s.on(std::declval<const proto::LinkOp::SetBoardLeds&>(), c, w)
           } -> std::same_as<ILinkEncoder::Outcome>;
           {
               s.on(std::declval<const proto::LinkOp::Ps2Frame&>(), c, w)
           } -> std::same_as<ILinkEncoder::Outcome>;
           {
               s.on(std::declval<const proto::LinkOp::SetOsdVisible&>(), c, w)
           } -> std::same_as<ILinkEncoder::Outcome>;
           {
               s.on(std::declval<const proto::LinkOp::MenuCtl&>(), c, w)
           } -> std::same_as<ILinkEncoder::Outcome>;
           {
               s.on(std::declval<const proto::LinkOp::PulseOption&>(), c, w)
           } -> std::same_as<ILinkEncoder::Outcome>;
           {
               s.on(std::declval<const proto::LinkOp::ApplyCheats&>(), c, w)
           } -> std::same_as<ILinkEncoder::Outcome>;
           {
               s.on(std::declval<const proto::LinkOp::SetDip&>(), c, w)
           } -> std::same_as<ILinkEncoder::Outcome>;
           {
               s.on(std::declval<const proto::LinkOp::SetCoreOption&>(), c, w)
           } -> std::same_as<ILinkEncoder::Outcome>;
           { s.misrouted(m, c, w) } -> std::same_as<ILinkEncoder::Outcome>;
       };

}
