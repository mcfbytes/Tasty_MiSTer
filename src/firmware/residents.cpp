// SPDX-License-Identifier: GPL-3.0-or-later
#include "residents.h"

#include <memory>
#include <string>
#include <utility>

#include "app/identity_latch.h"
#include "hal/video_out_decl.h"
#include "handoff_root.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "os/host_probe.h"
#include "svc/config.h"
#include "svc/config_snapshot.h"

namespace mister::fw {

using namespace mister;

Residents::Residents(
    const BootParts& plat,
    Ground& g,
    Wires& w,
    app::IStopSignal& stop,
    SessionMode& mode
) noexcept
    : front{mode.front(plat, g)},
      device{plat, stop, front->device_front(), g, w},
      face{front->face(plat, device)},
      face_parts{face->parts()},
      shots{app::ScreenshotPump::Wiring{
          .queue = device.shots(),
          .sink = face_parts.shot_sink,
          .config = infra::OptRef<const app::ConfigCell>{device.parts().cells.config},
          .identity = infra::OptRef<const app::IdentityLatch>{device.parts().cells.link.identity}
      }},
      game_id{device.parts().cells.owner.game_id, kHandoffRoot},
      replay{plat, device.parts(), w.replay, shots, face_parts.osd_close},
      rec{plat, device.parts(), w.rec, device.verdict(), replay.status()},
      tail{mode.tail(plat, device, replay, rec)},
      router{app::CmdRouter::Wiring{
          .mgl = face_parts.mgl,
          .video = device.video_pump(),
          .fb = face_parts.fb,
          .shots = shots,
          .replay = replay.replay_feeder_,
          .rec = rec.recorder_,
          .ui_requests = device.parts().wires.ui_requests,
          .stats = plat.stats
      }},
      fifo{device.open_cmd_fifo(plat, router)},
      zone_watch{os::HostProbePaths{}.zone_file, w.zone_kick},
      zone_follow{w.zone_kick},
      host_vitals{
          device.parts().wires.host_vitals.server(),
          plat.vfs.root_path(),
          os::HostProbePaths{},
          hal::transmitter_buses(plat.video, ERR_SITE()).value_or(std::nullopt)
      },
      diag_sampler{
          DiagSampler::Wiring{
              .stats = plat.stats,
              .events = device.events(),
              .ev = w.outcomes.evidence,
              .quiescing = g.wakes.quiescing,
              .diag = device.diag_log(),
              .rt_lane = plat.rt_lane
          },
          sources_(plat),
          device.diag_services()
      } {}

DiagSampler::Sources Residents::sources_(const BootParts& plat) noexcept {
    const DiagSampler::DeviceCells d = device.diag_sources(plat);
    const DeviceBlock::Parts p = device.parts();
    const SessionMode::Face::Parts& f = face_parts;
    return DiagSampler::Sources{
        .fifo = infra::opt_ref_of(fifo ? &fifo->stats_cell() : nullptr),
        .mgl = infra::opt_ref_of(face_parts.mgl ? &face_parts.mgl->stats_cell() : nullptr),
        .device = d,
        .video_stats = p.cells.video.stats,
        .video_geometry = p.cells.video.geometry,
        .video_wire = p.wires.video.wire(),
        .prelude_stats = p.cells.video.prelude,
        .ui_pages = f.ui_pages,
        .hd = f.hd,
        .hd_fatal = f.hd_fatal,
        .replay = replay.status(),
        .rec_capture = rec.status(),
        .rec_encode = rec.encode_status(),
        .rec_write = rec.rec_write_status(),
        .rec_avi = rec.avi_write_status(),
    };
}

void Residents::open(const BootParts& plat) noexcept {

    face->open();
    device.open_wires(plat);
    face->route_pages_to(router);
    face->lend_to_api(shots, replay.status());
    front->open_seat_fds(device);
}

void Residents::seat(const BootParts& plat) noexcept {
    diag_sampler.set_screenshot_dir(std::string{plat.vfs.root_path()} + "/screenshots");
    device.nic().build_bridge();
    device.seat_boot_cookie(plat);
}

void Residents::latch(const svc::ConfigSnapshot& boot) noexcept {

    device.latch_input();

    front->latch(device);
    face->latch(boot);
}

std::optional<ProcessMain> Residents::make_process_main(
    const MainCx& cx,
    xthread::SeatParkFds<SeatTag::Main> fds
) noexcept {
    const DeviceBlock::Parts p = device.parts();
    const infra::OptRef<ZoneFollow> zone{zone_follow};
    return std::optional<ProcessMain>{
        std::in_place,
        p.session.owner,
        cx.wires.outcomes,
        std::move(fds),
        p.wires.main_doorbells,
        zone
    };
}

std::optional<DiagMain> Residents::make_diag_main(
    const MainCx&,
    xthread::SeatParkFds<SeatTag::Diag> fds
) noexcept {
    return std::optional<DiagMain>{
        std::in_place,
        diag_sampler,
        host_vitals,
        std::move(fds),
        infra::OptRef<ZoneWatch>{zone_watch}
    };
}

std::optional<UiMain> Residents::make_ui_main(
    const MainCx& cx,
    xthread::SeatParkFds<SeatTag::Ui> fds
) noexcept {
    return std::optional<UiMain>{
        std::in_place,
        device.events(),
        std::move(fds),
        device.uart_handoffs(),
        UiMain::Wiring{
            .fifo = fifo ? infra::OptRef<app::CmdFifo>{*fifo} : infra::OptRef<app::CmdFifo>{},
            .mgl = face_parts.mgl,
            .video = device.video_pump(),
            .ui_sink = face_parts.ui_sink,
            .owner_events = device.owner_events(),
            .shots = shots,
            .replay = replay.replay_feeder_,
            .recorder = rec.recorder_,
            .launcher_screen = face_parts.launcher_screen,
            .terminal = face_parts.terminal,
            .api_desk = face_parts.api_desk,
            .mt32 = face_parts.mt32,
            .cd_notices = face_parts.cd_notices,
            .ui_round = face_parts.ui_round,
            .menu_keys = infra::OptRef<app::input::MenuKeyInbox>{device.menu_keys()},
            .link_rx = device.ui_rx(),
            .save_states = face_parts.save_states,
            .ui_writes = infra::OptRef<app::recents::UiWriteLane>{device.ui_writes()},
            .verdicts = face_parts.verdicts,
            .game_id = infra::OptRef<app::GameIdPump>{game_id},
            .owner_tick = tail->owner_tick(),
            .osd_endpoints = device.osd_endpoints()
        },
        cx.wires.pauses.ui()
    };
}

}
