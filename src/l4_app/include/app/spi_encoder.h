// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "app/carrier.h"
#include "app/link_encoder.h"
#include "app/wire_ctx.h"
#include "proto/build_generation.h"
#include "proto/link/link.h"
#include "proto/link_op.h"
#include "infra/seat.h"
#include "infra/tally.h"

namespace mister::hal {
class ISpiTransport;
}

namespace mister::svc::input {
class InputEmitter;
}

namespace mister::app {

class OsdWire;

class SpiEncoder final : public ILinkEncoder {
    TASTY_SEAT_RESIDENT(RT);

public:
    SpiEncoder(OsdWire& osd, svc::input::InputEmitter& em) noexcept;

    using Result = ILinkEncoder::Outcome;

    Outcome encode(
        const proto::LinkOp& op,
        const LinkOpCtx& ctx,
        const WireCtx& wx
    ) noexcept override;

    Outcome on(const proto::LinkOp::HoldReset& a, const LinkOpCtx& ctx, const WireCtx& wx) noexcept;

    [[nodiscard]] infra::Tally holds() const noexcept { return holds_; }

    Outcome on(
        const proto::LinkOp::ReleaseReset& a,
        const LinkOpCtx& ctx,
        const WireCtx& wx
    ) noexcept;
    Outcome on(
        const proto::LinkOp::WriteStatus& a,
        const LinkOpCtx& ctx,
        const WireCtx& wx
    ) noexcept;
    Outcome on(const proto::LinkOp::OsdFlush& a, const LinkOpCtx& ctx, const WireCtx& wx) noexcept;
    Outcome on(const proto::LinkOp::JoyEmit& a, const LinkOpCtx& ctx, const WireCtx& wx) noexcept;
    Outcome on(const proto::LinkOp::SendRtc& a, const LinkOpCtx& ctx, const WireCtx& wx) noexcept;
    Outcome on(
        const proto::LinkOp::BlockAnswer& a,
        const LinkOpCtx& ctx,
        const WireCtx& wx
    ) noexcept;
    Outcome on(const proto::LinkOp::BindJoy& a, const LinkOpCtx& ctx, const WireCtx& wx) noexcept;
    Outcome on(
        const proto::LinkOp::JoyRelease& a,
        const LinkOpCtx& ctx,
        const WireCtx& wx
    ) noexcept;
    Outcome on(const proto::LinkOp::JoyStick& a, const LinkOpCtx& ctx, const WireCtx& wx) noexcept;
    Outcome on(const proto::LinkOp::JoyPaddle& a, const LinkOpCtx& ctx, const WireCtx& wx) noexcept;
    Outcome on(
        const proto::LinkOp::JoySpinner& a,
        const LinkOpCtx& ctx,
        const WireCtx& wx
    ) noexcept;
    Outcome on(
        const proto::LinkOp::SetBoardLeds& a,
        const LinkOpCtx& ctx,
        const WireCtx& wx
    ) noexcept;
    Outcome on(const proto::LinkOp::Ps2Frame& a, const LinkOpCtx& ctx, const WireCtx& wx) noexcept;
    Outcome on(
        const proto::LinkOp::SetOsdVisible& a,
        const LinkOpCtx& ctx,
        const WireCtx& wx
    ) noexcept;
    Outcome on(const proto::LinkOp::MenuCtl& a, const LinkOpCtx& ctx, const WireCtx& wx) noexcept;
    Outcome on(
        const proto::LinkOp::PulseOption& a,
        const LinkOpCtx& ctx,
        const WireCtx& wx
    ) noexcept;
    Outcome on(
        const proto::LinkOp::ApplyCheats& a,
        const LinkOpCtx& ctx,
        const WireCtx& wx
    ) noexcept;
    Outcome on(const proto::LinkOp::SetDip& a, const LinkOpCtx& ctx, const WireCtx& wx) noexcept;
    Outcome on(
        const proto::LinkOp::SetCoreOption& a,
        const LinkOpCtx& ctx,
        const WireCtx& wx
    ) noexcept;
    Outcome misrouted(const proto::LinkOp& op, const LinkOpCtx& ctx, const WireCtx& wx) noexcept;

    void bind_pads(hal::ISpiTransport& link, Carrier pads, proto::BuildGeneration gen) noexcept;

    void drop_pads() noexcept;
    [[nodiscard]] bool pads_relayed() const noexcept;

    [[nodiscard]] infra::Tally link_op_misrouted() const noexcept { return link_op_misrouted_; }

private:
    void blank_scaler_(proto::link::Wire& wire) const noexcept;

    infra::Tally holds_{};
    OsdWire& osd_;
    svc::input::InputEmitter& em_;
    infra::Tally link_op_misrouted_{};
};

}
