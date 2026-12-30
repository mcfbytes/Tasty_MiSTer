// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "app/aperture_window_map.h"
#include "app/disk_lane.h"
#include "app/disk_lane_grant.h"
#include "app/disk_lane_route.h"
#include "app/disk_relays.h"
#include "app/evt_grant.h"
#include "app/evt_pump.h"
#include "app/evt_route.h"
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
#include "disc_wires.h"
#include "infra/error.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/seat_owner_io.h"
#include "infra/xthread/park_fds.h"
#include "infra/xthread/pause_latch.h"
#include "infra/xthread/park_wake.h"
#include "infra/xthread/wake_flag.h"
#include "io_riders.h"
#include "main_cx.h"
#include "open_verdict.h"
#include "seat_stops.h"
#include "os/epoll_set.h"
#include "os/monotonic_clock.h"
#include "proto/link/status_snapshot.h"
#include "svc/disc/chd_prefetch.h"
#include "svc/disc/disc_read_service.h"
#include "svc/disc/disc_store.h"
#include "svc/disc/prefetch_main.h"
#include "svc/disc/prefetch_park.h"
#include "svc/disc/prefetch_wires.h"
#include "svc/disc/unbound_disc.h"
#include "svc/file_slot_backend.h"
#include "svc/io_main.h"
#include "svc/io_pass.h"
#include "svc/save_stage_crossings.h"
#include "svc/save_stage_keeper.h"
#include "svc/storage_service.h"
#include "svc/vfs.h"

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
    DiscWires& wires;
    os::MonotonicClock& clock;
    xthread::WakeRef<SeatTag::Io> io_wake;
    SeatStops& stops;

    xthread::PauseLatch& io_pause;

    xthread::PauseLatch& prefetch_pause;
    xthread::WakeFlag& input_ctrl;
    infra::OptRef<const os::EpollSet> io_doorbells;
    app::DiskRelays& disk_relays;
    svc::disc::DiscReadService::GeomCell& geometry;
    svc::disc::DiscReadService::CountCell& counters;
    app::SectorGrantCell& sector_grant;
    app::SectorRouteCell& sector_route;
    app::SectorLeaseCell& sector_lease;
    app::EvtGrantCell& evt_grant;
    app::EvtRouteCell& evt_route;
    app::EvtLeaseCell& evt_lease;
    app::DiskLaneGrantCell& disk_grant;
    app::DiskLaneRouteCell& disk_route;
    app::DiskLaneLeaseCell& disk_lease;
    app::SysGrantCell& sys_grant;
    app::SysRouteCell& sys_route;
    app::SysLeaseCell& sys_lease;
    app::ShareGrantCell& share_grant;
    proto::link::StatusSnapshotCell& status;
    app::InfoNoticeCell& info;
    app::RumbleLevelsCell& rumble;
    const app::ApertureWindowMap<seat_owner::Io>& io_windows;
};

class DiscIoBlock {
    TASTY_SEAT_EXEMPT(boot);

public:
    struct Parts {
        svc::disc::DiscReadService& discs;
        app::WindowJobService& window_jobs;
        app::LwSectorEndpoint& lw_sector;
        app::EvtPump& evt_pump;
        app::OcramSectorEndpoint& ocram_sector;
        app::LwSysEndpoint& lw_sys;
        svc::SaveStageKeeper& save_keeper;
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

    [[nodiscard]] std::optional<svc::disc::PrefetchMain> make_prefetch_main(
        const MainCx& cx
    ) noexcept;

    [[nodiscard]] std::optional<svc::IoMain> make_io_main(
        const MainCx& cx,
        const IoRiders& riders
    ) noexcept;

    [[nodiscard]] const svc::disc::PrefetchWires& prefetch() const noexcept {
        return wires_.prefetch_;
    }

    [[nodiscard]] bool prefetch_open() const noexcept { return prefetch_fds_.has_value(); }

private:
    [[nodiscard]] std::optional<xthread::SeatParkFds<SeatTag::Prefetch>> open_prefetch_fds_(
        SeatStops& stops,
        OpenVerdict& verdict
    );
    [[nodiscard]] std::optional<xthread::SeatParkFds<SeatTag::Io>> open_io_fds_(
        xthread::WakeRef<SeatTag::Io> io_wake,
        SeatStops& stops,
        OpenVerdict& verdict
    );

    DiscWires& wires_;
    std::optional<xthread::SeatParkFds<SeatTag::Prefetch>> prefetch_fds_;
    std::optional<xthread::SeatParkFds<SeatTag::Io>> io_fds_;
    svc::SaveStageKeeper save_stage_keeper_;
    svc::SaveSlotBackends save_backends_;

    app::SaveUploadRelay save_relay_;
    svc::disc::ChdPrefetch chd_prefetch_;

    svc::disc::PrefetchParkAsker prefetch_park_;
    svc::disc::DiscStore disc_store_;

    svc::disc::DiscReadService discs_;
    app::LwSectorEndpoint lw_sector_;
    app::OcramEventRelay ocram_events_;
    app::EvtPump evt_pump_;
    app::OcramSectorEndpoint ocram_sector_;
    app::DiskLane disk_lane_;
    app::LwSysEndpoint lw_sys_;
    app::WindowJobService window_jobs_;
    app::ShareLane share_lane_;
};

}
