// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/spi_encoder.h"

#include <cstdint>
#include <span>

#include "app/encoder_roles.h"
#include "app/fenced_core_signals.h"
#include "app/link_op_dispatch.h"
#include "app/link_tx_channel.h"
#include "app/osd_wire.h"
#include "app/save_flush.h"
#include "app/session_tally.h"
#include "app/cheat_apply.h"
#include "app/core_option_acts.h"
#include "hal/spi_transport.h"
#include "hal/types.h"
#include "infra/prelude.h"
#include "proto/link/block_slots.h"
#include "proto/link/core_session.h"
#include "proto/link/joystick_port.h"
#include "proto/link_op.h"
#include "proto/osd_surface.h"
#include "proto/ps2_frame.h"
#include "proto/ps2_wire.h"
#include "proto/link/osd_transport.h"
#include "proto/link/spi_frame.h"
#include "proto/link/status_register.h"
#include "svc/input/input_emitter.h"

namespace mister::app {

namespace {

constexpr proto::OsdRow kOsdRowLimit = proto::OsdSurface::kMaxRows.end();
constexpr proto::PlayerIndex kPlayerLimit{proto::link::JoystickPort::kMaxPorts};
constexpr proto::SlotIndex kBlockSlotLimit{proto::kBlockSlots};
}

SpiEncoder::SpiEncoder(
    hal::ISpiTransport& link,
    OsdWire& osd,
    svc::input::InputEmitter& em
) noexcept
    : link_(link),
      osd_(osd),
      em_(em) {}

ILinkEncoder::Outcome SpiEncoder::encode(
    const proto::LinkOp& op,
    const LinkOpCtx& ctx,
    const WireCtx& wire
) noexcept {
    TASTY_SEAT_BODY(SpiEncoder);
    return infra::dispatch<LinkOpRoutes<OpTarget::Wire>>(op, *this, ctx, wire);
}

ILinkEncoder::Outcome SpiEncoder::on(
    const proto::LinkOp::HoldReset&,
    const LinkOpCtx&,
    const WireCtx& wire
) noexcept {
    TASTY_SEAT_BODY(SpiEncoder);
    wire.signals.set_core_reset(true);
    holds_.add();
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome SpiEncoder::on(
    const proto::LinkOp::ReleaseReset&,
    const LinkOpCtx&,
    const WireCtx& wire
) noexcept {
    TASTY_SEAT_BODY(SpiEncoder);
    wire.signals.set_core_reset(false);
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome SpiEncoder::on(
    const proto::LinkOp::WriteStatus& a,
    const LinkOpCtx&,
    const WireCtx& wire
) noexcept {
    TASTY_SEAT_BODY(SpiEncoder);
    if (!wire.session.terms().bursts_status) {
        return ILinkEncoder::Outcome::Dropped;
    }
    if (!a.field.fits_status())
        return ILinkEncoder::Outcome::Dropped;
    if (auto r = wire.session.apply(proto::StatusEdit::field(a.field, a.value)); !r) {
        return ILinkEncoder::Outcome::Dropped;
    }
    return ILinkEncoder::Outcome::EncodedStatusChange;
}

ILinkEncoder::Outcome SpiEncoder::on(
    const proto::LinkOp::OsdFlush& a,
    const LinkOpCtx& ctx,
    const WireCtx&
) noexcept {
    TASTY_SEAT_BODY(SpiEncoder);
    if ((a.rows > 1) || a.row >= kOsdRowLimit) {
        return ILinkEncoder::Outcome::Dropped;
    }
    proto::link::OsdTransport osd;
    proto::link::SpiFrame frame{link_};
    const proto::OsdRow row = a.row;
    Ex<void> flushed;
    if (a.bytes == proto::TxSlabId{}) {
        proto::OsdSurface::Row sampled;
        if (osd_.surface().sample(row, sampled) == 0) {
            return ILinkEncoder::Outcome::Dropped;
        }
        flushed = osd.flush_row(
            frame,
            row,
            std::span<const std::uint8_t>(sampled.b, sizeof sampled.b)
        );
    } else {
        const auto bytes = ctx.tx.bytes(a.bytes);
        flushed = osd.flush_row(frame, row, bytes);
    }
    if (!flushed) {
        return ILinkEncoder::Outcome::Dropped;
    }
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome SpiEncoder::on(
    const proto::LinkOp::JoyEmit& a,
    const LinkOpCtx&,
    const WireCtx&
) noexcept {
    TASTY_SEAT_BODY(SpiEncoder);
    if (a.player >= kPlayerLimit) {
        return ILinkEncoder::Outcome::Dropped;
    }
    const auto r = em_.submit(frame_, a.player, proto::PadMasks{a.mask, a.autofire});
    if (!r || !*r) {
        return ILinkEncoder::Outcome::Dropped;
    }
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome SpiEncoder::on(
    const proto::LinkOp::BindJoy& a,
    const LinkOpCtx&,
    const WireCtx& wire
) noexcept {
    TASTY_SEAT_BODY(SpiEncoder);
    proto::JoystickWire jw{};
    jw.joyswap = a.joyswap;
    jw.suppress_analog_followup = a.suppress_analog_followup;
    jw.joy_transl = a.joy_transl;

    jw.analog_capable = wire.session.terms().analog_capable;
    jw.analog_word = wire.session.capabilities().io_version != hal::IoVersion{0};
    em_.joysticks().configure(jw);
    return ILinkEncoder::Outcome::Encoded;
}

void SpiEncoder::bind_pads(Carrier pads, proto::BuildGeneration gen) noexcept {

    if (link_carries(pads)) {
        em_.bind_pads(frame_);
    } else {
        em_.bind_relay(gen);
    }
}

void SpiEncoder::drop_pads() noexcept {
    em_.hold_pads();
}

bool SpiEncoder::pads_relayed() const noexcept {
    return em_.pads_relayed();
}

ILinkEncoder::Outcome SpiEncoder::on(
    const proto::LinkOp::JoyRelease& a,
    const LinkOpCtx&,
    const WireCtx&
) noexcept {
    TASTY_SEAT_BODY(SpiEncoder);
    if (a.player >= kPlayerLimit) {
        return ILinkEncoder::Outcome::Dropped;
    }
    const auto r = em_.release(frame_, a.player, a.mask);
    if (!r || !*r) {
        return ILinkEncoder::Outcome::Dropped;
    }
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome SpiEncoder::on(
    const proto::LinkOp::JoyStick& a,
    const LinkOpCtx&,
    const WireCtx&
) noexcept {
    TASTY_SEAT_BODY(SpiEncoder);
    if (a.player >= kPlayerLimit) {
        return ILinkEncoder::Outcome::Dropped;
    }
    if (!em_.push_stick(frame_, a.player, a.side, a.pos)) {
        return ILinkEncoder::Outcome::Dropped;
    }
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome SpiEncoder::on(
    const proto::LinkOp::Ps2Frame& a,
    const LinkOpCtx&,
    const WireCtx&
) noexcept {
    TASTY_SEAT_BODY(SpiEncoder);
    const proto::Ps2Frame& frame = a.frame;
    if (frame.len == 0 || !proto::write_ps2_frame(frame_, frame)) {
        return ILinkEncoder::Outcome::Dropped;
    }
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome SpiEncoder::on(
    const proto::LinkOp::SendRtc& a,
    const LinkOpCtx&,
    const WireCtx& wire
) noexcept {
    TASTY_SEAT_BODY(SpiEncoder);
    const auto r = wire.session.send_rtc_image(a.image);
    if (!r) {
        return ILinkEncoder::Outcome::Dropped;
    }
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome SpiEncoder::on(
    const proto::LinkOp::BlockAnswer& a,
    const LinkOpCtx&,
    const WireCtx& wire
) noexcept {
    TASTY_SEAT_BODY(SpiEncoder);
    if (a.slot >= kBlockSlotLimit) {
        return ILinkEncoder::Outcome::Dropped;
    }

    const auto r = wire.slots.answer_read(a.slot, a.lba, a.bytes, a.ack);
    if (!r || !*r) {
        return ILinkEncoder::Outcome::Dropped;
    }
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome SpiEncoder::on(
    const proto::LinkOp::SaveUpload&,
    const LinkOpCtx& ctx,
    const WireCtx&
) noexcept {
    TASTY_SEAT_BODY(SpiEncoder);
    if (!ctx.roles || !ctx.roles->saves) {
        return ILinkEncoder::Outcome::Dropped;
    }
    if (!ctx.roles->saves->counted()) {
        return ILinkEncoder::Outcome::Dropped;
    }
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome SpiEncoder::on(
    const proto::LinkOp::PulseOption& a,
    const LinkOpCtx&,
    const WireCtx& wire
) noexcept {
    TASTY_SEAT_BODY(SpiEncoder);

    if (!wire.session.terms().bursts_status) {
        return ILinkEncoder::Outcome::Dropped;
    }
    if (auto r = wire.session.pulse(a.bit); !r)
        return ILinkEncoder::Outcome::Dropped;
    return ILinkEncoder::Outcome::EncodedStatusChange;
}

ILinkEncoder::Outcome SpiEncoder::on(
    const proto::LinkOp::ApplyCheats&,
    const LinkOpCtx& ctx,
    const WireCtx&
) noexcept {
    TASTY_SEAT_BODY(SpiEncoder);

    if (!ctx.roles || !ctx.roles->cheats) {
        return ILinkEncoder::Outcome::Dropped;
    }
    if (!ctx.roles->cheats->apply_cheats_counted(ctx.roles->cheat_call)) {
        return ILinkEncoder::Outcome::Dropped;
    }
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome SpiEncoder::on(
    const proto::LinkOp::SetDip& a,
    const LinkOpCtx& ctx,
    const WireCtx& wire
) noexcept {
    TASTY_SEAT_BODY(SpiEncoder);

    if (!ctx.roles || !ctx.roles->acts) {
        return ILinkEncoder::Outcome::Dropped;
    }
    if (const auto r = ctx.roles->acts->set_dip_counted(ctx.core, a.row, a.choice); !r) {
        wire.tally.last_error = r.error();
        return ILinkEncoder::Outcome::Dropped;
    }
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome SpiEncoder::on(
    const proto::LinkOp::SetCoreOption& a,
    const LinkOpCtx& ctx,
    const WireCtx& wire
) noexcept {
    TASTY_SEAT_BODY(SpiEncoder);
    if (!ctx.roles || !ctx.roles->acts) {
        return ILinkEncoder::Outcome::Dropped;
    }
    if (const auto r = ctx.roles->acts->set_option_counted(ctx.core, a.row, a.choice); !r) {
        wire.tally.last_error = r.error();
        return ILinkEncoder::Outcome::Dropped;
    }
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome SpiEncoder::on(
    const proto::LinkOp::SetOsdVisible& a,
    const LinkOpCtx&,
    const WireCtx&
) noexcept {
    TASTY_SEAT_BODY(SpiEncoder);

    if (!osd_.set_show(a.show, a.target)) {
        return ILinkEncoder::Outcome::Dropped;
    }
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome SpiEncoder::on(
    const proto::LinkOp::MenuCtl& a,
    const LinkOpCtx&,
    const WireCtx&
) noexcept {
    TASTY_SEAT_BODY(SpiEncoder);

    if (!osd_.menu_ctl(a.enable))
        return ILinkEncoder::Outcome::Dropped;
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome SpiEncoder::misrouted(
    const proto::LinkOp&,
    const LinkOpCtx&,
    const WireCtx&
) noexcept {
    TASTY_SEAT_BODY(SpiEncoder);
    link_op_misrouted_.add();
    return ILinkEncoder::Outcome::Dropped;
}

static_assert(LinkOpWireSink<SpiEncoder>);

}
