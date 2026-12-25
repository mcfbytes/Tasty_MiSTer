// SPDX-License-Identifier: GPL-3.0-or-later
#include "mains.h"

#include <utility>

#include "infra/opt_ref.h"
#include "infra/wired_end.h"
#include "infra/xthread/pause_latches.h"
#include "io_riders.h"

namespace mister::fw {

using infra::wired_end;
using namespace mister;

Mains::Mains(const BootParts& plat, const MainCx& cx, Residents& r, SpinePark park) noexcept
    : rt{plat.exec,
         plat.link_timing,
         app::RtMain::Wiring{
             .session = infra::OptRef<app::LinkSession>{r.device.link_session()},
             .input = infra::OptRef<app::input::InputEmit>{r.device.input_emit()},
             .osd = infra::OptRef<app::OsdWire>{r.device.osd_wire()},
             .timer = infra::OptRef<reactor::RoundTimer>{plat.round_timer},
             .input_kick = infra::OptRef<
                 xthread::CoalescedKick<SeatTag::Input, SeatTag::RT>>{r.device.rt_input_kick()},
             .frames = infra::OptRef<app::CoreFrameCounter>{r.device.frame_counter()},
             .scanout = r.front->scanout(),
             .replay = app::RtMain::Wiring::ReplayEnds::of(
                 infra::OptRef<app::replay::ReplayGate>{r.replay.replay_gate_},
                 wired_end(r.replay.ring().receiver(), "ReplayRing receiver")
             ),
             .lamp = app::RtMain::Wiring::LampEnds::of(
                 plat.disk_lamp,
                 infra::OptRef<const xthread::WakeFlag>{r.device.disk_activity()}
             ),
         }},
      main{r.make_process_main(cx, std::move(*park.main))},
      diag{r.make_diag_main(cx, std::move(*park.diag))},
      ui{r.make_ui_main(cx, std::move(*park.ui))},
      frame{r.device.make_frame_main(cx)},
      input{r.device.make_input_main(cx)},
      pcm{r.device.make_pcm_main(cx)},
      prefetch{r.device.make_prefetch_main(cx)},
      io{r.device.make_io_main(cx)},
      nic{r.device.make_nic_main(cx)},
      capture{r.rec.make_capture_main(cx)},
      encode{r.rec.make_encode_main(cx)},
      rec_write{r.rec.make_rec_write_main(cx)} {
    if (io)
        r.device.ride_io(*io, riders_(r, cx));
}

IoRiders Mains::riders_(Residents& r, const MainCx& cx) noexcept {
    return IoRiders{
        .save_states = r.face_parts.save_states,
        .ui_writes = cx.wires.device.ui_writes_,
        .doc_reads = cx.wires.device.doc_reads_,
        .disk_relays = cx.wires.device.disk_relays_
    };
}

Mains::Latched::Latched(const MainCx& cx, Residents& r) noexcept
    : launcher{r.front->make_launcher_main(cx)},
      hd{r.face->make_hd_main(cx)},
      connect{r.face->make_connect_main(cx)},
      api{r.face->make_api_main(cx)} {}

void Mains::latch(const MainCx& cx, Residents& r) noexcept {
    if (latched)
        return;
    latched.emplace(cx, r);
}

MainSlots Mains::slots() noexcept {
    MainSlots out;
    out.bind(&rt);
    if (diag)
        out.bind(&*diag);
    if (ui)
        out.bind(&*ui);
    if (frame)
        out.bind(&*frame);
    if (input)
        out.bind(&*input);
    if (pcm)
        out.bind(&*pcm);
    if (prefetch)
        out.bind(&*prefetch);
    if (io)
        out.bind(&*io);
    if (nic)
        out.bind(&*nic);
    if (capture)
        out.bind(&*capture);
    if (encode)
        out.bind(&*encode);
    if (rec_write)
        out.bind(&*rec_write);
    if (latched) {
        if (latched->launcher)
            out.bind(&*latched->launcher);
        if (latched->hd)
            out.bind(&*latched->hd);
        if (latched->connect)
            out.bind(&*latched->connect);
        if (latched->api)
            out.bind(&*latched->api);
    }
    return out;
}

infra::SeatSet Mains::pause_seats() noexcept {
    const MainSlots bound = slots();
    infra::SeatSet live;
    for (const SeatTag seat : xthread::PauseLatches::kSeats) {
        if (bound.bound(seat))
            live.insert(seat);
    }
    return live;
}

}
