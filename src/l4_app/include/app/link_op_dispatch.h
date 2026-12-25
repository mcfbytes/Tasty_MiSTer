// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <concepts>
#include <type_traits>
#include <utility>

#include "app/link_encoder.h"
#include "app/delivered.h"
#include "app/link_op_ctx.h"
#include "app/link_op_facts.h"
#include "app/mount_ctx.h"
#include "app/transfer_ctx.h"
#include "app/wire_ctx.h"
#include "infra/message_sum.h"
#include "proto/link/link.h"
#include "proto/link/pad_ports.h"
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
               s.on(std::declval<const proto::LinkOp::SaveUpload&>(), c, w)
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

template <class S>
concept LinkOpFrameSink = std::same_as<typename S::Result, Delivered>
    && requires(S& s, const proto::LinkOp& m, const LinkOpCtx& c, proto::link::Link& link) {
           {
               s.on(std::declval<const proto::LinkOp::StagedFrame&>(), c, link)
           } -> std::same_as<Delivered>;
           { s.misrouted(m, c, link) } -> std::same_as<Delivered>;
       };

template <class S>
concept LinkOpSessionSink = std::same_as<typename S::Result, ILinkEncoder::Outcome>
    && requires(S& s, const proto::LinkOp& m, const LinkOpCtx& c) {
           {
               s.on(std::declval<const proto::LinkOp::BindDecoders&>(), c)
           } -> std::same_as<ILinkEncoder::Outcome>;
           {
               s.on(std::declval<const proto::LinkOp::BindFacts&>(), c)
           } -> std::same_as<ILinkEncoder::Outcome>;
           {
               s.on(std::declval<const proto::LinkOp::BindConfig&>(), c)
           } -> std::same_as<ILinkEncoder::Outcome>;
           {
               s.on(std::declval<const proto::LinkOp::BindUart&>(), c)
           } -> std::same_as<ILinkEncoder::Outcome>;
           {
               s.on(std::declval<const proto::LinkOp::RebootNow&>(), c)
           } -> std::same_as<ILinkEncoder::Outcome>;
           {
               s.on(std::declval<const proto::LinkOp::ApplyCore&>(), c)
           } -> std::same_as<ILinkEncoder::Outcome>;
           {
               s.on(std::declval<const proto::LinkOp::AbortSwitch&>(), c)
           } -> std::same_as<ILinkEncoder::Outcome>;
           {
               s.on(std::declval<const proto::LinkOp::BindIdentity&>(), c)
           } -> std::same_as<ILinkEncoder::Outcome>;
           {
               s.on(std::declval<const proto::LinkOp::DropCore&>(), c)
           } -> std::same_as<ILinkEncoder::Outcome>;
           {
               s.on(std::declval<const proto::LinkOp::AdoptCore&>(), c)
           } -> std::same_as<ILinkEncoder::Outcome>;
           {
               s.on(std::declval<const proto::LinkOp::SessionUp&>(), c)
           } -> std::same_as<ILinkEncoder::Outcome>;
           {
               s.on(std::declval<const proto::LinkOp::CoreReset&>(), c)
           } -> std::same_as<ILinkEncoder::Outcome>;
           {
               s.on(std::declval<const proto::LinkOp::LoadFacts&>(), c)
           } -> std::same_as<ILinkEncoder::Outcome>;
           {
               s.on(std::declval<const proto::LinkOp::MailboxWrite&>(), c)
           } -> std::same_as<ILinkEncoder::Outcome>;
           {
               s.on(std::declval<const proto::LinkOp::OcramRun&>(), c)
           } -> std::same_as<ILinkEncoder::Outcome>;
           {
               s.on(std::declval<const proto::LinkOp::RearmLink&>(), c)
           } -> std::same_as<ILinkEncoder::Outcome>;
           {
               s.on(std::declval<const proto::LinkOp::SetKeyMap&>(), c)
           } -> std::same_as<ILinkEncoder::Outcome>;
           {
               s.on(std::declval<const proto::LinkOp::EndLoading&>(), c)
           } -> std::same_as<ILinkEncoder::Outcome>;
           {
               s.on(std::declval<const proto::LinkOp::ApplyUart&>(), c)
           } -> std::same_as<ILinkEncoder::Outcome>;
           { s.misrouted(m, c) } -> std::same_as<ILinkEncoder::Outcome>;
       };

template <class S>
concept LinkOpTransferSink = std::same_as<typename S::Result, Delivered>
    && requires(S& s, const proto::LinkOp& m, const LinkOpCtx& c, const TransferCtx& x) {
           { s.on(std::declval<const proto::LinkOp::FileTx&>(), c, x) } -> std::same_as<Delivered>;
           {
               s.on(std::declval<const proto::LinkOp::StagePayload&>(), c, x)
           } -> std::same_as<Delivered>;
           {
               s.on(std::declval<const proto::LinkOp::PlainDownload&>(), c, x)
           } -> std::same_as<Delivered>;
           {
               s.on(std::declval<const proto::LinkOp::StageDiscPayload&>(), c, x)
           } -> std::same_as<Delivered>;
           {
               s.on(std::declval<const proto::LinkOp::StageReset&>(), c, x)
           } -> std::same_as<Delivered>;
           {
               s.on(std::declval<const proto::LinkOp::SetWideIndex&>(), c, x)
           } -> std::same_as<Delivered>;
           { s.misrouted(m, c, x) } -> std::same_as<Delivered>;
       };

template <class S>
concept LinkOpMountSink = std::same_as<typename S::Result, ILinkEncoder::Outcome>
    && requires(S& s, const proto::LinkOp& m, const LinkOpCtx& c, const MountCtx& x) {
           {
               s.on(std::declval<const proto::LinkOp::BindSlot&>(), c, x)
           } -> std::same_as<ILinkEncoder::Outcome>;
           {
               s.on(std::declval<const proto::LinkOp::BindMount&>(), c, x)
           } -> std::same_as<ILinkEncoder::Outcome>;
           {
               s.on(std::declval<const proto::LinkOp::StageMount&>(), c, x)
           } -> std::same_as<ILinkEncoder::Outcome>;
           {
               s.on(std::declval<const proto::LinkOp::AnnounceMount&>(), c, x)
           } -> std::same_as<ILinkEncoder::Outcome>;
           {
               s.on(std::declval<const proto::LinkOp::StageCheats&>(), c, x)
           } -> std::same_as<ILinkEncoder::Outcome>;
           {
               s.on(std::declval<const proto::LinkOp::AttachSave&>(), c, x)
           } -> std::same_as<ILinkEncoder::Outcome>;
           {
               s.on(std::declval<const proto::LinkOp::DetachSave&>(), c, x)
           } -> std::same_as<ILinkEncoder::Outcome>;
           { s.misrouted(m, c, x) } -> std::same_as<ILinkEncoder::Outcome>;
       };

template <class S>
concept LinkOpOptionsSink = std::same_as<typename S::Result, ILinkEncoder::Outcome>
    && requires(S& s, const proto::LinkOp& m, const LinkOpCtx& c, typename S::Host& h) {
           {
               s.on(std::declval<const proto::LinkOp::BindSlotConfig&>(), c, h)
           } -> std::same_as<ILinkEncoder::Outcome>;
           {
               s.on(std::declval<const proto::LinkOp::SaveAsk&>(), c, h)
           } -> std::same_as<ILinkEncoder::Outcome>;
           { s.misrouted(m, c, h) } -> std::same_as<ILinkEncoder::Outcome>;
       };

[[nodiscard]] constexpr bool admitted(Window w, const LinkOpCtx& c) noexcept {
    switch (w) {
        case Window::None:
            return true;
        case Window::Framed:
            return !c.windows_closed;
        case Window::FramedLive:
            return !c.windows_closed && c.live;
        case Window::FramedReady:
            return !c.windows_closed && c.live && c.core_ready;
    }
    return false;
}

struct LinkOpAnswerRoutes {

    struct AnswerOnly {};
    template <class A>
    static constexpr bool routed = answer_for(A::kKind) != RefusedAnswer::None;
};

using AnswerOnly = LinkOpAnswerRoutes::AnswerOnly;

template <class S>
concept LinkOpAnswerSink = std::same_as<typename S::Result, Delivered>
    && requires(S& s, const proto::LinkOp& m, const LinkOpCtx& c, const TransferCtx& x) {
           {
               s.on(std::declval<const proto::LinkOp::FileTx&>(), c, AnswerOnly{}, x)
           } -> std::same_as<Delivered>;
           {
               s.on(std::declval<const proto::LinkOp::StagePayload&>(), c, AnswerOnly{}, x)
           } -> std::same_as<Delivered>;
           { s.misrouted(m, c, AnswerOnly{}, x) } -> std::same_as<Delivered>;
       };

struct LinkOpPadRoutes {
    template <class A>
    static constexpr bool routed = pad_for(A::kKind) != Pad::None;
};

template <class S>
concept LinkOpPadSink = requires(S& s, const proto::LinkOp& m) {
    { s.on(std::declval<const proto::LinkOp::JoyEmit&>()) } -> std::same_as<bool>;
    { s.on(std::declval<const proto::LinkOp::JoyRelease&>()) } -> std::same_as<bool>;
    { s.on(std::declval<const proto::LinkOp::JoyStick&>()) } -> std::same_as<bool>;
    { s.misrouted(m) } -> std::same_as<bool>;
};

struct LinkOpJoyPort {
    using Result = bool;

    static constexpr proto::PlayerIndex kPortLimit{proto::link::kPadPorts};

    static bool joy_port(proto::PlayerIndex player) noexcept { return player < kPortLimit; }

    bool on(const proto::LinkOp::JoyEmit& a) const noexcept { return joy_port(a.player); }

    bool on(const proto::LinkOp::JoyRelease& a) const noexcept { return joy_port(a.player); }

    bool on(const proto::LinkOp::JoyStick& a) const noexcept { return joy_port(a.player); }

    bool misrouted(const proto::LinkOp&) const noexcept { return false; }
};

static_assert(LinkOpPadSink<LinkOpJoyPort>);

}
