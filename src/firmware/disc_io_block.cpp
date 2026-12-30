// SPDX-License-Identifier: GPL-3.0-or-later
#include "disc_io_block.h"

#include <memory>
#include <utility>

#include "app/flat_save_servant.h"
#include "app/pcm/mailbox_relay.h"
#include "app/pcm/pcm_ring_feeder.h"
#include "infra/prelude.h"
#include "io_lanes.h"
#include "wires.h"

namespace mister::fw {

using namespace mister;

DiscIoBlock::DiscIoBlock(const DiscIoWiring& w, OpenVerdict& verdict) noexcept
    : wires_(w.wires),
      prefetch_fds_(open_prefetch_fds_(w.stops, verdict)),
      io_fds_(open_io_fds_(w.io_wake, w.stops, verdict)),
      save_stage_keeper_(w.plat.vfs, w.clock, w.wires.save_stage_orders_, w.wires.save_stage_cell_),
      save_backends_{
          svc::make_save_slot_backends(w.plat.vfs, save_stage_keeper_, w.wires.mount_refusal_cell_)
      },
      save_relay_{w.io_wake, std::make_unique<app::FlatSaveServant>(save_stage_keeper_)},
      chd_prefetch_{w.wires.prefetch_},
      prefetch_park_{w.wires.prefetch_},
      disc_store_{w.plat.vfs, w.geometry, w.counters, infra::OptRef{chd_prefetch_}},
      discs_(
          w.io_wake,
          {.geometry = w.geometry,
           .counters = w.counters,
           .reader = infra::OptRef<svc::disc::IDiscReader>{disc_store_},
           .mounter = infra::OptRef<svc::disc::IDiscMounter>{disc_store_}}
      ),
      lw_sector_(
          app::LwSectorEndpoint::Wiring{
              .grant = w.sector_grant,
              .route = w.sector_route,
              .lease = w.sector_lease,
              .geometry = w.geometry,
              .doorbells = w.io_doorbells
          }
      ),
      ocram_events_(
          app::OcramEventRelay::Wiring{
              .status = w.status,
              .info = w.info,
              .rumble = w.rumble,
              .input_wake = w.input_ctrl.kicker()
          }
      ),
      evt_pump_(
          app::EvtPump::Wiring{
              .grant = w.evt_grant,
              .route = w.evt_route,
              .lease = w.evt_lease,
              .doorbells = w.io_doorbells
          }
      ),
      ocram_sector_(
          app::OcramSectorEndpoint::Wiring{
              .grant = w.sector_grant,
              .route = w.sector_route,
              .lease = w.sector_lease,
              .geometry = w.geometry,
              .pump = evt_pump_,
              .events = infra::OptRef<app::OcramEventRelay>{ocram_events_}
          }
      ),
      disk_lane_(
          app::DiskLane::Wiring{
              .grant = w.disk_grant,
              .route = w.disk_route,
              .lease = w.disk_lease,
              .pump = evt_pump_,
              .floors = wires_.slot_doors_.floors(),
              .clock = w.clock
          }
      ),
      lw_sys_(
          app::LwSysEndpoint::Wiring{
              .grant = w.sys_grant,
              .route = w.sys_route,
              .lease = w.sys_lease,
              .snapshots = w.status,
              .doorbells = w.io_doorbells
          }
      ),
      window_jobs_(w.plat.vfs, w.io_windows, w.plat.fpga_mem, w.io_wake),
      share_lane_(
          app::ShareLane::Wiring{
              .grant = w.share_grant,
              .vfs = w.plat.vfs,
              .map = w.io_windows,
              .aperture = w.plat.fpga_mem
          }
      ) {}

DiscIoBlock::Parts DiscIoBlock::parts() noexcept {
    return Parts{
        .discs = discs_,
        .window_jobs = window_jobs_,
        .lw_sector = lw_sector_,
        .evt_pump = evt_pump_,
        .ocram_sector = ocram_sector_,
        .lw_sys = lw_sys_,
        .save_keeper = save_stage_keeper_,
        .io_pass = wires_.io_pass_,
    };
}

app::LinkSessionParts::Services DiscIoBlock::services(
    app::pcm::PcmRingFeeder& feeder,
    app::pcm::MailboxRelay& mailbox,
    app::DiskRelays& disks
) noexcept {
    return app::LinkSessionParts::Services{
        .feeder = feeder,
        .prefetch = prefetch_park_,
        .mailbox = mailbox,
        .disks = disks,
        .saves = save_relay_,
        .discs = discs_,
        .window_jobs = window_jobs_,
        .save_backends = save_backends_,
        .storage_life = wires_.storage_,
        .disc_backend = disc_store_,
    };
}

std::optional<xthread::SeatParkFds<SeatTag::Prefetch>> DiscIoBlock::open_prefetch_fds_(
    SeatStops& stops,
    OpenVerdict& verdict
) {
    if (auto po = wires_.prefetch_.open(); !po) {
        verdict.refuse("T-PREFETCH: PrefetchWires::open", po.error());
        return std::nullopt;
    }
    auto fds = stops.open(wires_.prefetch_.wake);
    if (!fds) {
        verdict.refuse("T-PREFETCH: ParkFds::create", fds.error());
        return std::nullopt;
    }
    return std::optional<xthread::SeatParkFds<SeatTag::Prefetch>>{std::move(*fds)};
}

std::optional<xthread::SeatParkFds<SeatTag::Io>> DiscIoBlock::open_io_fds_(
    xthread::WakeRef<SeatTag::Io> io_wake,
    SeatStops& stops,
    OpenVerdict& verdict
) {
    auto fds = stops.open(io_wake);
    if (!fds) {
        verdict.refuse("T-IO: ParkFds::create", fds.error());
        return std::nullopt;
    }
    return std::optional<xthread::SeatParkFds<SeatTag::Io>>{std::move(*fds)};
}

std::optional<svc::disc::PrefetchMain> DiscIoBlock::make_prefetch_main(const MainCx& cx) noexcept {
    if (!prefetch_fds_)
        return std::nullopt;
    return std::optional<svc::disc::PrefetchMain>{
        std::in_place,
        wires_.prefetch_,
        std::move(*prefetch_fds_),
        cx.wires.pauses.prefetch()
    };
}

std::optional<svc::IoMain> DiscIoBlock::make_io_main(
    const MainCx& cx,
    const IoRiders& riders
) noexcept {
    if (!io_fds_)
        return std::nullopt;
    const auto& doorbells = cx.wires.device.io_doorbells_;
    if (!doorbells)
        return std::nullopt;

    auto lanes = std::make_unique<IoLanes>(IoLaneSet{
        .discs = discs_,
        .lw_sector = lw_sector_,
        .evt_pump = evt_pump_,
        .ocram_sector = ocram_sector_,
        .disk_lane = disk_lane_,
        .lw_sys = lw_sys_,
        .window_jobs = window_jobs_,
        .disk_relays = riders.disk_relays,
        .save_relay = save_relay_,
        .save_states = riders.save_states,
        .ui_writes = riders.ui_writes,
        .doc_reads = riders.doc_reads,
        .keeper = save_stage_keeper_,
        .share = share_lane_,
        .storage = wires_.storage_
    });

    if (riders.save_states) {
        const mister::SeatScope publishes_as_ui{mister::SeatTag::Ui};
        riders.save_states->start();
    }
    return std::optional<svc::IoMain>{
        std::in_place,
        std::move(*io_fds_),
        cx.wires.pauses.io(),
        *doorbells,
        std::move(lanes),
        infra::OptRef{wires_.io_pass_}
    };
}

}
