// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "app/aperture_window_map.h"
#include "app/disk_relays.h"
#include "app/info_notice.h"
#include "app/link_session_parts.h"
#include "app/recents/ui_write_lane.h"
#include "app/lw_sector_endpoint.h"
#include "app/lw_sys_endpoint.h"
#include "app/ocram_event_relay.h"
#include "app/ocram_sector_endpoint.h"
#include "app/rumble_levels.h"
#include "app/save_state_attach.h"
#include "app/save_upload_relay.h"
#include "app/share_grant.h"
#include "app/share_lane.h"
#include "app/sector_grant.h"
#include "app/sector_route.h"
#include "app/sys_grant.h"
#include "app/sys_route.h"
#include "app/window_job_service.h"
#include "boot_parts.h"
#include "cores/mount_reads.h"
#include "cores/remount_asked.h"
#include "infra/error.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/seat_owner_io.h"
#include "infra/xthread/wake_flag.h"
#include "open_verdict.h"
#include "os/epoll_set.h"
#include "os/monotonic_clock.h"
#include "proto/link/status_snapshot.h"
#include "svc/disc/chd_prefetch.h"
#include "svc/disc/disc_read_service.h"
#include "svc/disc/disc_store.h"
#include "svc/disc/prefetch_main.h"
#include "svc/disc/unbound_disc.h"
#include "svc/file_slot_backend.h"
#include "svc/io_main.h"
#include "svc/io_pass.h"
#include "svc/mount_refusal.h"
#include "svc/save_stage_crossings.h"
#include "svc/save_stage_keeper.h"
#include "svc/storage_service.h"
#include "svc/vfs.h"
#include "thread_assembly.h"

namespace mister::app {
class DiskRelays;

namespace pcm {
class MailboxRelay;
class PcmRingFeeder;
}
}

namespace mister::fw {

struct DiscIoWiring {
    const BootParts& plat;
    os::MonotonicClock& clock;
    xthread::WakeFlag& io_wake;
    xthread::WakeFlag& main_wake;
    xthread::WakeFlag& input_ctrl;
    infra::OptRef<const os::EpollSet> io_doorbells;
    app::DiskRelays& disk_relays;
    svc::disc::DiscReadService::GeomCell& geometry;
    svc::disc::DiscReadService::CountCell& counters;
    app::SectorGrantCell& sector_grant;
    app::SectorRouteCell& sector_route;
    app::SectorLeaseCell& sector_lease;
    app::SysGrantCell& sys_grant;
    app::SysRouteCell& sys_route;
    app::SysLeaseCell& sys_lease;
    app::ShareGrantCell& share_grant;
    proto::link::StatusSnapshotCell& status;
    app::InfoNoticeCell& info;
    app::RumbleLevelsCell& rumble;
};

class DiscIoBlock {
    TASTY_SEAT_EXEMPT(boot);

public:
    struct Parts {
        svc::disc::DiscReadService& discs;
        svc::StorageService& storage;
        app::WindowJobService& window_jobs;
        app::ApertureWindowMap<seat_owner::Io>& io_windows;
        app::LwSectorEndpoint& lw_sector;
        app::OcramSectorEndpoint& ocram_sector;
        app::LwSysEndpoint& lw_sys;
        svc::SaveStageOrders& save_orders;
        const svc::SaveStageCell& save_cell;
        cores::RemountCell& remount;
        cores::MountReadsCell& mount_reads;
        svc::MountRefusalCell& mount_refusals;
        const svc::IoPassCell& io_pass;
    };

    DiscIoBlock(const DiscIoWiring& w, OpenVerdict& verdict) noexcept;
    DiscIoBlock(const DiscIoBlock&) = delete;
    DiscIoBlock& operator=(const DiscIoBlock&) = delete;

    [[nodiscard]] Parts parts() noexcept;

    [[nodiscard]] app::LinkSessionParts::Services services(
        app::pcm::PcmRingFeeder& feeder,
        app::pcm::MailboxRelay& mailbox,
        app::DiskRelays& disks
    ) noexcept;

    void bind_disc_seats(ThreadAssembly::SeatMains& mains) noexcept;
    void open_io_seats(
        ThreadAssembly::SeatMains& mains,
        infra::OptRef<app::SaveStateAttach> save_states,
        app::recents::UiWriteLane& ui_writes,
        app::DiskRelays& disk_relays,
        OpenVerdict& verdict
    ) noexcept;

    [[nodiscard]] const svc::disc::ChdPrefetch& prefetch() const noexcept { return prefetch_; }

    [[nodiscard]] bool prefetch_open() const noexcept { return prefetch_main_.has_value(); }

    [[nodiscard]] svc::SaveStageOrders& save_orders() noexcept { return save_stage_orders_; }

    [[nodiscard]] const svc::SaveStageCell& save_cell() const noexcept { return save_stage_cell_; }

private:
    [[nodiscard]] std::optional<svc::disc::PrefetchMain> open_prefetch_main_(
        xthread::WakeFlag& main_wake,
        OpenVerdict& verdict
    );
    [[nodiscard]] std::optional<svc::IoMain> open_io_main_(
        xthread::WakeFlag& io_wake,
        xthread::WakeFlag& main_wake,
        infra::OptRef<const os::EpollSet> doorbells,
        OpenVerdict& verdict
    );

    template <class Lane>
    [[nodiscard]] bool rides_io_(Lane& lane, const char* what, OpenVerdict& verdict) noexcept;

    svc::disc::ChdPrefetch prefetch_;
    std::optional<svc::disc::PrefetchMain> prefetch_main_;
    svc::IoPassCell io_pass_{};
    std::optional<svc::IoMain> io_main_;
    svc::SaveStageOrders save_stage_orders_;
    svc::SaveStageCell save_stage_cell_{};
    cores::RemountCell remount_cell_{};
    cores::MountReadsCell mount_reads_cell_{};
    svc::MountRefusalCell mount_refusal_cell_{};
    svc::SaveStageKeeper save_stage_keeper_;
    svc::SaveSlotBackends save_backends_;
    app::SaveUploadRelay save_relay_;
    svc::StorageService storage_;
    svc::disc::DiscStore disc_store_;
    svc::disc::DiscReadService discs_;
    app::LwSectorEndpoint lw_sector_;
    app::OcramEventRelay ocram_events_;
    app::OcramSectorEndpoint ocram_sector_;
    app::LwSysEndpoint lw_sys_;
    app::ApertureWindowMap<seat_owner::Io> io_window_map_;
    app::WindowJobService window_jobs_;
    app::ShareLane share_lane_;
};

}
