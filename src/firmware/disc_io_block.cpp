// SPDX-License-Identifier: GPL-3.0-or-later
#include "disc_io_block.h"

#include <memory>
#include <utility>

#include "app/flat_save_servant.h"
#include "app/pcm/mailbox_relay.h"
#include "app/pcm/pcm_ring_feeder.h"
#include "infra/prelude.h"
#include "svc/io_coworker.h"
#include "wires.h"

namespace mister::fw {

using namespace mister;

template <class Lane>
bool DiscIoBlock::rides_io_(
    svc::IoMain& io,
    Lane& lane,
    const char* what,
    OpenVerdict& verdict
) noexcept {
    const Ex<void> added = io.add_coworker(lane, svc::lane_class_of<Lane>);
    if (added)
        return true;
    verdict.refuse(what, added.error());
    return false;
}

DiscIoBlock::DiscIoBlock(const DiscIoWiring& w, OpenVerdict& verdict) noexcept
    : wires_(w.wires),
      prefetch_fds_(open_prefetch_fds_(w.stops, verdict)),
      io_fds_(open_io_fds_(w.io_wake, w.stops, verdict)),
      save_stage_keeper_(w.plat.vfs, w.clock, wires_.save_stage_orders_, wires_.save_stage_cell_),
      save_backends_{
          svc::make_save_slot_backends(w.plat.vfs, save_stage_keeper_, wires_.mount_refusal_cell_)
      },
      save_relay_{w.io_wake, std::make_unique<app::FlatSaveServant>(save_stage_keeper_)},
      disc_store_{w.plat.vfs, w.geometry, w.counters, wires_.prefetch_},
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
              .discs = discs_,
              .doorbells = w.io_doorbells,
              .saves = infra::OptRef<const svc::ISaveFilesOnIo>{wires_.storage_}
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
      ocram_sector_(
          app::OcramSectorEndpoint::Wiring{
              .grant = w.sector_grant,
              .route = w.sector_route,
              .lease = w.sector_lease,
              .geometry = w.geometry,
              .discs = discs_,
              .doorbells = w.io_doorbells,
              .saves = infra::OptRef<const svc::ISaveFilesOnIo>{wires_.storage_},
              .events = infra::OptRef<app::OcramEventRelay>{ocram_events_}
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
      io_window_map_{w.plat.aperture_node},
      window_jobs_(w.plat.vfs, io_window_map_, w.plat.fpga_mem, w.io_wake),
      share_lane_(
          app::ShareLane::Wiring{
              .grant = w.share_grant,
              .vfs = w.plat.vfs,
              .map = io_window_map_,
              .aperture = w.plat.fpga_mem
          }
      ) {}

DiscIoBlock::Parts DiscIoBlock::parts() noexcept {
    return Parts{
        .discs = discs_,
        .storage = wires_.storage_,
        .window_jobs = window_jobs_,
        .io_windows = io_window_map_,
        .lw_sector = lw_sector_,
        .ocram_sector = ocram_sector_,
        .lw_sys = lw_sys_,
        .save_orders = wires_.save_stage_orders_,
        .save_cell = wires_.save_stage_cell_,
        .remount = wires_.remount_cell_,
        .mount_reads = wires_.mount_reads_cell_,
        .mount_refusals = wires_.mount_refusal_cell_,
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
        .prefetch = wires_.prefetch_,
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

void DiscIoBlock::ride_io(svc::IoMain& io, const IoRiders& riders, OpenVerdict& verdict) noexcept {

    (void)rides_io_(io, discs_, "T-IO: add_coworker(discs)", verdict);
    (void)rides_io_(io, lw_sector_, "T-IO: add_coworker(lw_sector)", verdict);
    (void)rides_io_(io, ocram_sector_, "T-IO: add_coworker(ocram_sector)", verdict);
    (void)rides_io_(io, lw_sys_, "T-IO: add_coworker(lw_sys)", verdict);
    (void)rides_io_(io, window_jobs_, "T-IO: add_coworker(window_jobs)", verdict);
    (void)rides_io_(io, riders.disk_relays, "T-IO: add_coworker(disk_relays)", verdict);
    (void)rides_io_(io, save_relay_, "T-IO: add_coworker(save_relay)", verdict);
    if (riders.save_states
        && rides_io_(io, *riders.save_states, "T-IO: add_coworker(save_states)", verdict)) {
        const mister::SeatScope publishes_as_ui{mister::SeatTag::Ui};
        riders.save_states->start();
    }
    (void)rides_io_(io, riders.ui_writes, "T-IO: add_coworker(ui_writes)", verdict);
    (void)rides_io_(io, riders.doc_reads, "T-IO: add_coworker(doc_reads)", verdict);
    (void)rides_io_(io, save_stage_keeper_, "T-IO: add_coworker(save_stage_keeper)", verdict);
    (void)rides_io_(io, share_lane_, "T-IO: add_coworker(share_lane)", verdict);

    (void)rides_io_(io, wires_.storage_, "T-IO: add_coworker(storage)", verdict);
}

std::optional<xthread::SeatParkFds<SeatTag::Prefetch>> DiscIoBlock::open_prefetch_fds_(
    SeatStops& stops,
    OpenVerdict& verdict
) {
    if (auto po = wires_.prefetch_.open(); !po) {
        verdict.refuse("T-PREFETCH: ChdPrefetch::open", po.error());
        return std::nullopt;
    }
    auto fds = stops.open(wires_.prefetch_.wake());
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

std::optional<svc::IoMain> DiscIoBlock::make_io_main(const MainCx& cx) noexcept {
    if (!io_fds_)
        return std::nullopt;
    const auto& doorbells = cx.wires.device.io_doorbells_;
    if (!doorbells)
        return std::nullopt;
    return std::optional<svc::IoMain>{
        std::in_place,
        std::move(*io_fds_),
        cx.wires.pauses.io(),
        *doorbells,
        infra::OptRef{wires_.io_pass_}
    };
}

}
