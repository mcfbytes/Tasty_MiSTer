// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/spi_encoder.h"

#include <array>
#include <cstdint>
#include <span>

#include "app/encoder_roles.h"
#include "app/fbuf_words.h"
#include "app/fenced_core_signals.h"
#include "app/link_op_wire.h"
#include "app/link_tx_channel.h"
#include "app/osd_wire.h"
#include "app/session_tally.h"
#include "app/cheat_apply.h"
#include "app/core_option_acts.h"
#include "hal/fb_layout.h"
#include "hal/fb_picture.h"
#include "hal/fb_scan_box.h"
#include "hal/spi_transport.h"
#include "hal/types.h"
#include "infra/prelude.h"
#include "os/screen_types.h"
#include "proto/link/block_slots.h"
#include "proto/link/core_session.h"
#include "proto/link/joystick_port.h"
#include "proto/link_frame.h"
#include "proto/link_op.h"
#include "proto/osd_surface.h"
#include "proto/ps2_frame.h"
#include "proto/ps2_wire.h"
#include "proto/uio_opcodes.h"
#include "proto/link/osd_transport.h"
#include "proto/link/spi_frame.h"
#include "proto/link/status_register.h"
#include "proto/link/wire.h"
#include "svc/input/input_emitter.h"

namespace mister::app {

namespace {

constexpr proto::OsdRow kOsdRowLimit = proto::OsdSurface::kMaxRows.end();
constexpr proto::PlayerIndex kPlayerLimit{proto::link::JoystickPort::kMaxPorts};
constexpr proto::SlotIndex kBlockSlotLimit{proto::kBlockSlots};

constexpr hal::FbScanBox kNowhere = hal::FbScanBox::at(
    hal::FbScanBox::kPastColumn,
    hal::FbScanBox::kPastLine,
    os::ScreenColumns{2048},
    os::ScreenLines{2048}
);

constexpr hal::FbPicture kUnseen{
    .width = os::ScreenColumns{16},
    .height = os::ScreenLines{16},
    .layout = hal::FbLayout::of(hal::FbFormat::Rgb565, hal::ChannelOrder::Rgb),
    .window = kNowhere
};
constexpr std::array<hal::LinkWord, 10> kEmptyWindow = fbuf_words(kUnseen, hal::FabricAddr{});
}

SpiEncoder::SpiEncoder(OsdWire& osd, svc::input::InputEmitter& em) noexcept : osd_(osd), em_(em) {}

void SpiEncoder::blank_scaler_(proto::link::Wire& wire) const noexcept {
    if (wire.line().busy())
        return;
    proto::link::SpiFrame frame{wire.port()};
    const auto takes = frame.open(proto::LinkSel::Io, proto::word(proto::UioOp::SetFbuf));
    if (!takes || *takes == hal::LinkWord{})
        return;
    for (const hal::LinkWord w : kEmptyWindow) {
        if (!frame.word(w))
            return;
    }
}

ILinkEncoder::Outcome SpiEncoder::encode(
    const proto::LinkOp& op,
    const LinkOpCtx& ctx,
    const WireCtx& wx
) noexcept {
    TASTY_SEAT_BODY(SpiEncoder);
    return infra::dispatch<LinkOpRoutes<OpTarget::Wire>>(op, *this, ctx, wx);
}

ILinkEncoder::Outcome SpiEncoder::on(
    const proto::LinkOp::HoldReset& a,
    const LinkOpCtx& ctx,
    const WireCtx& wx
) noexcept {
    TASTY_SEAT_BODY(SpiEncoder);

    if (a.picture == proto::LinkOp::TeardownPicture::Blank && ctx.core_ready)
        blank_scaler_(wx.wire);
    wx.signals.set_core_reset(wx.wire, true);
    holds_.add();
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome SpiEncoder::on(
    const proto::LinkOp::ReleaseReset&,
    const LinkOpCtx&,
    const WireCtx& wx
) noexcept {
    TASTY_SEAT_BODY(SpiEncoder);
    wx.signals.set_core_reset(wx.wire, false);
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome SpiEncoder::on(
    const proto::LinkOp::WriteStatus& a,
    const LinkOpCtx&,
    const WireCtx& wx
) noexcept {
    TASTY_SEAT_BODY(SpiEncoder);
    if (!wx.session.terms().bursts_status) {
        return ILinkEncoder::Outcome::Dropped;
    }
    if (!a.field.fits_status())
        return ILinkEncoder::Outcome::Dropped;
    if (auto r = wx.session.apply(wx.wire, proto::StatusEdit::field(a.field, a.value)); !r) {
        return ILinkEncoder::Outcome::Dropped;
    }
    return ILinkEncoder::Outcome::EncodedStatusChange;
}

ILinkEncoder::Outcome SpiEncoder::on(
    const proto::LinkOp::OsdFlush& a,
    const LinkOpCtx& ctx,
    const WireCtx& wx
) noexcept {
    TASTY_SEAT_BODY(SpiEncoder);
    if ((a.rows > 1) || a.row >= kOsdRowLimit) {
        return ILinkEncoder::Outcome::Dropped;
    }
    proto::link::OsdTransport osd;
    proto::link::SpiFrame frame{wx.wire.port()};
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
    const WireCtx& wx
) noexcept {
    TASTY_SEAT_BODY(SpiEncoder);
    if (a.player >= kPlayerLimit) {
        return ILinkEncoder::Outcome::Dropped;
    }
    proto::link::SpiFrame frame{wx.wire.port()};
    const auto r = em_.submit(frame, a.player, proto::PadMasks{a.mask, a.autofire});
    if (!r || !*r) {
        return ILinkEncoder::Outcome::Dropped;
    }
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome SpiEncoder::on(
    const proto::LinkOp::BindJoy& a,
    const LinkOpCtx&,
    const WireCtx& wx
) noexcept {
    TASTY_SEAT_BODY(SpiEncoder);
    proto::JoystickWire jw{};
    jw.joyswap = a.joyswap;
    jw.suppress_analog_followup = a.suppress_analog_followup;
    jw.translation = a.translation;

    jw.analog_capable = wx.session.terms().analog_capable;
    jw.analog_word = wx.session.capabilities().io_version != hal::IoVersion{0};
    em_.joysticks().configure(jw);
    return ILinkEncoder::Outcome::Encoded;
}

void SpiEncoder::bind_pads(
    hal::ISpiTransport& link,
    Carrier pads,
    proto::BuildGeneration gen
) noexcept {

    if (link_carries(pads)) {
        proto::link::SpiFrame frame{link};
        em_.bind_pads(frame);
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
    const WireCtx& wx
) noexcept {
    TASTY_SEAT_BODY(SpiEncoder);
    if (a.player >= kPlayerLimit) {
        return ILinkEncoder::Outcome::Dropped;
    }
    proto::link::SpiFrame frame{wx.wire.port()};
    const auto r = em_.release(frame, a.player, a.mask);
    if (!r || !*r) {
        return ILinkEncoder::Outcome::Dropped;
    }
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome SpiEncoder::on(
    const proto::LinkOp::JoyStick& a,
    const LinkOpCtx&,
    const WireCtx& wx
) noexcept {
    TASTY_SEAT_BODY(SpiEncoder);
    if (a.player >= kPlayerLimit) {
        return ILinkEncoder::Outcome::Dropped;
    }
    proto::link::SpiFrame frame{wx.wire.port()};
    if (!em_.push_stick(frame, a.player, a.side, a.pos)) {
        return ILinkEncoder::Outcome::Dropped;
    }
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome SpiEncoder::on(
    const proto::LinkOp::JoyPaddle& a,
    const LinkOpCtx&,
    const WireCtx& wx
) noexcept {
    TASTY_SEAT_BODY(SpiEncoder);
    if (a.player >= kPlayerLimit) {
        return ILinkEncoder::Outcome::Dropped;
    }
    proto::link::SpiFrame frame{wx.wire.port()};
    if (!em_.push_paddle(frame, a.player, a.pos)) {
        return ILinkEncoder::Outcome::Dropped;
    }
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome SpiEncoder::on(
    const proto::LinkOp::JoySpinner& a,
    const LinkOpCtx&,
    const WireCtx& wx
) noexcept {
    TASTY_SEAT_BODY(SpiEncoder);
    if (a.player >= kPlayerLimit) {
        return ILinkEncoder::Outcome::Dropped;
    }
    proto::link::SpiFrame frame{wx.wire.port()};
    if (!em_.push_spinner(frame, a.player, a.step)) {
        return ILinkEncoder::Outcome::Dropped;
    }
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome SpiEncoder::on(
    const proto::LinkOp::SetBoardLeds& a,
    const LinkOpCtx&,
    const WireCtx& wx
) noexcept {
    TASTY_SEAT_BODY(SpiEncoder);
    const std::array words{a.word};
    proto::link::SpiFrame frame{wx.wire.port()};
    if (!proto::send_frame(frame, proto::UioOp::Leds, words)) {
        return ILinkEncoder::Outcome::Dropped;
    }
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome SpiEncoder::on(
    const proto::LinkOp::Ps2Frame& a,
    const LinkOpCtx&,
    const WireCtx& wx
) noexcept {
    TASTY_SEAT_BODY(SpiEncoder);
    const proto::Ps2Frame& frame = a.frame;
    proto::link::SpiFrame wire_frame{wx.wire.port()};
    if (frame.len == 0 || !proto::write_ps2_frame(wire_frame, frame)) {
        return ILinkEncoder::Outcome::Dropped;
    }
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome SpiEncoder::on(
    const proto::LinkOp::SendRtc& a,
    const LinkOpCtx&,
    const WireCtx& wx
) noexcept {
    TASTY_SEAT_BODY(SpiEncoder);
    const auto r = wx.session.send_rtc_image(wx.wire, a.image);
    if (!r) {
        return ILinkEncoder::Outcome::Dropped;
    }
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome SpiEncoder::on(
    const proto::LinkOp::BlockAnswer& a,
    const LinkOpCtx&,
    const WireCtx& wx
) noexcept {
    TASTY_SEAT_BODY(SpiEncoder);
    if (a.slot >= kBlockSlotLimit) {
        return ILinkEncoder::Outcome::Dropped;
    }

    const auto r = wx.slots.answer_read(wx.wire.port(), a.slot, a.lba, a.bytes, a.ack);
    if (!r || !*r) {
        return ILinkEncoder::Outcome::Dropped;
    }
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome SpiEncoder::on(
    const proto::LinkOp::PulseOption& a,
    const LinkOpCtx&,
    const WireCtx& wx
) noexcept {
    TASTY_SEAT_BODY(SpiEncoder);

    if (!wx.session.terms().bursts_status) {
        return ILinkEncoder::Outcome::Dropped;
    }
    if (auto r = wx.session.pulse(wx.wire, a.bit); !r)
        return ILinkEncoder::Outcome::Dropped;
    return ILinkEncoder::Outcome::EncodedStatusChange;
}

ILinkEncoder::Outcome SpiEncoder::on(
    const proto::LinkOp::ApplyCheats&,
    const LinkOpCtx& ctx,
    const WireCtx& wx
) noexcept {
    TASTY_SEAT_BODY(SpiEncoder);

    if (!ctx.roles || !ctx.roles->cheats) {
        return ILinkEncoder::Outcome::Dropped;
    }
    if (!ctx.roles->cheats->apply_cheats_counted(wx.wire, ctx.roles->cheat_call)) {
        return ILinkEncoder::Outcome::Dropped;
    }
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome SpiEncoder::on(
    const proto::LinkOp::SetDip& a,
    const LinkOpCtx& ctx,
    const WireCtx& wx
) noexcept {
    TASTY_SEAT_BODY(SpiEncoder);

    if (!ctx.roles || !ctx.roles->acts) {
        return ILinkEncoder::Outcome::Dropped;
    }
    if (const auto r = ctx.roles->acts->set_dip_counted(wx.wire, ctx.core, a.row, a.choice); !r) {
        wx.tally.last_error = r.error();
        return ILinkEncoder::Outcome::Dropped;
    }
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome SpiEncoder::on(
    const proto::LinkOp::SetCoreOption& a,
    const LinkOpCtx& ctx,
    const WireCtx& wx
) noexcept {
    TASTY_SEAT_BODY(SpiEncoder);
    if (!ctx.roles || !ctx.roles->acts) {
        return ILinkEncoder::Outcome::Dropped;
    }
    if (const auto r = ctx.roles->acts->set_option_counted(wx.wire, ctx.core, a.row, a.choice);
        !r) {
        wx.tally.last_error = r.error();
        return ILinkEncoder::Outcome::Dropped;
    }
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome SpiEncoder::on(
    const proto::LinkOp::SetOsdVisible& a,
    const LinkOpCtx&,
    const WireCtx& wx
) noexcept {
    TASTY_SEAT_BODY(SpiEncoder);

    if (!osd_.set_show(wx.wire.port(), a.show, a.target)) {
        return ILinkEncoder::Outcome::Dropped;
    }
    return ILinkEncoder::Outcome::Encoded;
}

ILinkEncoder::Outcome SpiEncoder::on(
    const proto::LinkOp::MenuCtl& a,
    const LinkOpCtx&,
    const WireCtx& wx
) noexcept {
    TASTY_SEAT_BODY(SpiEncoder);

    if (!osd_.menu_ctl(wx.wire.port(), a.enable))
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
