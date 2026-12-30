// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/input/ps2_egress.h"

#include "app/input/lw_pad_endpoint.h"
#include "app/link_tx_channel.h"
#include "cores/input_sink.h"
#include "proto/link_op.h"
#include "proto/ps2_frame.h"
#include "infra/tally.h"

namespace mister::app::input {

Ps2Egress::Flushed Ps2Egress::flush_ps2_frames_(
    bool muted,
    const svc::InputGates& gates,
    InputKeyCounts& keys,
    proto::Ps2Keyboard& kbd,
    proto::Ps2Mouse& mouse,
    Carrier to
) {
    Flushed out{false, gates};
    if (muted) {

        while (kbd.next_frame()) {
        }
        while (mouse.next_frame()) {
        }
        return out;
    }

    const bool lw = to.lw && to.lw->keys_bound();
    while (has_room_(lw, to)) {
        const auto frame = kbd.next_frame();
        if (!frame)
            break;
        if (lw && to.lw->offer(*frame)) {
            out.framed = true;
            activity_.add();
            continue;
        }
        if (!to.inbox.push(proto::LinkOp::Ps2Frame{*frame})) {
            keys.keys_dropped.add();
            out.gates.keys_lost = true;
            return out;
        }
        out.framed = true;
        activity_.add();
    }
    while (has_room_(lw, to)) {
        const auto frame = mouse.next_frame();
        if (!frame)
            break;
        if (lw && to.lw->offer(*frame)) {
            out.framed = true;
            continue;
        }
        if (!to.inbox.push(proto::LinkOp::Ps2Frame{*frame}))
            break;
        out.framed = true;
    }
    if (lw)
        to.lw->store_events();
    return out;
}

bool Ps2Egress::has_room_(bool lw, const Carrier& to) noexcept {
    return to.inbox.ring().size() < proto::kLinkTxCapacity && (!lw || to.lw->takes_event());
}

bool Ps2Egress::flush_sink_frames(cores::IInputSink& sink, Carrier to) noexcept {
    bool framed = false;
    const bool lw = to.lw && to.lw->keys_bound();
    while (has_room_(lw, to)) {
        const auto frame = sink.next_frame();
        if (!frame)
            break;
        if (lw && to.lw->offer(*frame)) {
            framed = true;
            continue;
        }
        if (!to.inbox.push(proto::LinkOp::Ps2Frame{*frame}))
            break;
        framed = true;
    }
    if (lw)
        to.lw->store_events();
    return framed;
}

svc::InputGates Ps2Egress::sweep_dropped_keys_(
    const svc::InputGates& gates,
    InputKeyCounts& keys,
    proto::Ps2Keyboard& kbd
) noexcept {
    svc::InputGates out = gates;
    if (const proto::FrameDrops drops = kbd.overflow_drops(); drops != wm_frame_drops_) {
        keys.keys_dropped.add(drops.since(wm_frame_drops_));
        out.keys_lost = true;
        wm_frame_drops_ = drops;
        sweep_owed_ = true;
        diag_.appendf(
            "{\"t\":\"input_drop\",\"ring\":\"keys\",\"cap\":%u,"
            "\"dropped\":%s}",
            static_cast<unsigned>(proto::Ps2Keyboard::capacity()),
            keys.keys_dropped.text().c_str()
        );
    }

    if (!sweep_owed_ || kbd.queued() >= proto::Ps2Keyboard::capacity())
        return out;
    sweep_owed_ = false;
    const unsigned released = kbd.release_all();

    wm_frame_drops_ = kbd.overflow_drops();
    keys.key_sweeps.add();
    keys.keys_released.add(infra::Tally{released});
    return out;
}

void Ps2Egress::note_dropped_mouse_(const proto::Ps2Mouse& mouse) noexcept {
    const proto::FrameDrops drops = mouse.overflow_drops();
    if (drops == wm_mouse_drops_)
        return;
    wm_mouse_drops_ = drops;
    diag_.appendf(
        "{\"t\":\"input_drop\",\"ring\":\"mouse\",\"cap\":%u,\"dropped\":%s}",
        static_cast<unsigned>(proto::Ps2Mouse::capacity()),
        drops.text().c_str()
    );
}

}
