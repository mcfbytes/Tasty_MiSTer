// SPDX-License-Identifier: GPL-3.0-or-later
#include "disc_io_block.h"

#include <memory>
#include <utility>

#include "app/flat_save_servant.h"
#include "app/pcm/mailbox_relay.h"
#include "app/pcm/pcm_ring_feeder.h"
#include "infra/prelude.h"
#include "svc/io_coworker.h"

namespace mister::fw {

using namespace mister;

template <class Lane>
bool DiscIoBlock::rides_io_(Lane& lane, const char* what, OpenVerdict& verdict) noexcept {
    const Ex<void> added = seated(io_main_, "T-IO bound past a refused open")
                               .add_coworker(lane, svc::lane_class_of<Lane>);
    if (added)
        return true;
    verdict.refuse(what, added.error());
    return false;
}

DiscIoBlock::DiscIoBlock(const DiscIoWiring& w, OpenVerdict& verdict) noexcept
    : prefetch_main_(open_prefetch_main_(w.main_wake, verdict)),
      io_main_(open_io_main_(w.io_wake, w.main_wake, w.io_doorbells, verdict)),
      save_stage_orders_(w.io_wake),
      save_stage_keeper_(w.plat.vfs, w.clock, save_stage_orders_, save_stage_cell_),
      save_backends_{
          svc::make_save_slot_backends(w.plat.vfs, save_stage_keeper_, mount_refusal_cell_)
      },
      save_relay_{
          w.plat.link,
          w.io_wake,
          std::make_unique<app::FlatSaveServant>(save_stage_keeper_)
      },
      storage_(w.io_wake),
      disc_store_{w.plat.vfs, w.geometry, w.counters, prefetch_},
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
              .saves = infra::OptRef<const svc::ISaveFilesOnIo>{storage_}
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
              .saves = infra::OptRef<const svc::ISaveFilesOnIo>{storage_},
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
        .storage = storage_,
        .window_jobs = window_jobs_,
        .io_windows = io_window_map_,
        .lw_sector = lw_sector_,
        .ocram_sector = ocram_sector_,
        .lw_sys = lw_sys_,
        .save_orders = save_stage_orders_,
        .save_cell = save_stage_cell_,
        .remount = remount_cell_,
        .mount_reads = mount_reads_cell_,
        .mount_refusals = mount_refusal_cell_,
        .io_pass = io_pass_,
    };
}

app::LinkSessionParts::Services DiscIoBlock::services(
    app::pcm::PcmRingFeeder& feeder,
    app::pcm::MailboxRelay& mailbox,
    app::DiskRelays& disks
) noexcept {
    return app::LinkSessionParts::Services{
        .feeder = feeder,
        .prefetch = prefetch_,
        .mailbox = mailbox,
        .disks = disks,
        .saves = save_relay_,
        .discs = discs_,
        .window_jobs = window_jobs_,
        .save_backends = save_backends_,
        .storage_life = infra::OptRef<svc::IStorageLifecycle>{storage_},
        .disc_backend = infra::OptRef<svc::IStorageBackend>{disc_store_},
    };
}

void DiscIoBlock::bind_disc_seats(ThreadAssembly::SeatMains& mains) noexcept {
    mains.bind(&seated(prefetch_main_, "T-PREFETCH bound past a refused open"));
}

void DiscIoBlock::open_io_seats(
    ThreadAssembly::SeatMains& mains,
    infra::OptRef<app::SaveStateAttach> save_states,
    app::recents::UiWriteLane& ui_writes,
    app::DiskRelays& disk_relays,
    OpenVerdict& verdict
) noexcept {

    (void)rides_io_(discs_, "T-IO: add_coworker(discs)", verdict);
    (void)rides_io_(lw_sector_, "T-IO: add_coworker(lw_sector)", verdict);
    (void)rides_io_(ocram_sector_, "T-IO: add_coworker(ocram_sector)", verdict);
    (void)rides_io_(lw_sys_, "T-IO: add_coworker(lw_sys)", verdict);
    (void)rides_io_(window_jobs_, "T-IO: add_coworker(window_jobs)", verdict);
    (void)rides_io_(disk_relays, "T-IO: add_coworker(disk_relays)", verdict);
    (void)rides_io_(save_relay_, "T-IO: add_coworker(save_relay)", verdict);
    if (save_states && rides_io_(*save_states, "T-IO: add_coworker(save_states)", verdict)) {
        const mister::SeatScope publishes_as_ui{mister::SeatTag::Ui};
        save_states->start();
    }
    (void)rides_io_(ui_writes, "T-IO: add_coworker(ui_writes)", verdict);
    (void)rides_io_(save_stage_keeper_, "T-IO: add_coworker(save_stage_keeper)", verdict);
    (void)rides_io_(share_lane_, "T-IO: add_coworker(share_lane)", verdict);

    (void)rides_io_(storage_, "T-IO: add_coworker(storage)", verdict);

    mains.bind(&seated(io_main_, "T-IO bound past a refused open"));
}

std::optional<svc::disc::PrefetchMain> DiscIoBlock::open_prefetch_main_(
    xthread::WakeFlag& main_wake,
    OpenVerdict& verdict
) {
    if (auto po = prefetch_.open(); !po) {
        verdict.refuse("T-PREFETCH: ChdPrefetch::open", po.error());
    } else if (auto fds = xthread::ParkFds::create(prefetch_.wake()); !fds) {
        verdict.refuse("T-PREFETCH: ParkFds::create", fds.error());
    } else {
        return std::optional<svc::disc::PrefetchMain>{
            std::in_place,
            prefetch_,
            std::move(*fds),
            infra::OptRef{main_wake}
        };
    }
    return std::nullopt;
}

std::optional<svc::IoMain> DiscIoBlock::open_io_main_(
    xthread::WakeFlag& io_wake,
    xthread::WakeFlag& main_wake,
    infra::OptRef<const os::EpollSet> doorbells,
    OpenVerdict& verdict
) {
    if (auto fds = xthread::ParkFds::create(io_wake); !fds) {
        verdict.refuse("T-IO: ParkFds::create", fds.error());
        return std::nullopt;
    } else {
        if (!doorbells)
            return std::nullopt;
        return std::optional<svc::IoMain>{
            std::in_place,
            std::move(*fds),
            infra::OptRef{main_wake},
            *doorbells,
            infra::OptRef{io_pass_}
        };
    }
}

}
