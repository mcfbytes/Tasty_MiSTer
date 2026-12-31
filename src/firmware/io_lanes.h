// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <utility>

#include "app/disk_lane.h"
#include "app/disk_relays.h"
#include "app/doc_read_lane.h"
#include "app/evt_pump.h"
#include "app/lw_sector_endpoint.h"
#include "app/lw_sys_endpoint.h"
#include "app/ocram_sector_endpoint.h"
#include "app/recents/ui_write_lane.h"
#include "app/save_state_attach.h"
#include "app/save_upload_relay.h"
#include "app/share_lane.h"
#include "app/window_job_service.h"
#include "infra/opt_ref.h"
#include "infra/park_timeout.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "svc/disc/disc_read_service.h"
#include "svc/io_coworker.h"
#include "svc/save_files_on_io.h"
#include "svc/save_stage_keeper.h"
#include "svc/storage_service.h"

namespace mister::fw {

[[nodiscard]] inline infra::OptRef<const svc::ISaveFilesOnIo> saves_of(
    const svc::StorageService& storage
) noexcept {
    return infra::OptRef<const svc::ISaveFilesOnIo>{storage};
}

struct IoLaneSet {
    svc::disc::DiscReadService& discs;
    app::LwSectorEndpoint& lw_sector;
    app::EvtPump& evt_pump;
    app::OcramSectorEndpoint& ocram_sector;
    app::DiskLane& disk_lane;
    app::LwSysEndpoint& lw_sys;
    app::WindowJobService& window_jobs;
    app::DiskRelays& disk_relays;
    app::SaveUploadRelay& save_relay;
    infra::OptRef<app::SaveStateAttach> save_states{};
    app::recents::UiWriteLane& ui_writes;
    app::DocReadLane& doc_reads;
    svc::SaveStageKeeper& keeper;
    app::ShareLane& share;
    svc::StorageService& storage;
};

template <class Set>
class IoLanesOf final : public svc::IIoBody {
    TASTY_SEAT_RESIDENT(Io);

public:
    explicit IoLanesOf(Set lanes) noexcept : lanes_(std::move(lanes)) {}

    void serve(svc::LaneClass cls) noexcept override {
        TASTY_SEAT_BODY(IoLanesOf);
        switch (cls) {
            case svc::LaneClass::Deadline:
                serve_deadline_();
                break;
            case svc::LaneClass::Bulk:
                serve_bulk_();
                break;
        }
    }

    [[nodiscard]] bool deadline_idle() const noexcept override {
        TASTY_SEAT_BODY(IoLanesOf);
        bool idle = true;
        each_deadline_([&idle](const auto& lane) noexcept { idle = idle && lane.idle(); });
        return idle;
    }

    [[nodiscard]] bool idle() const noexcept override {
        TASTY_SEAT_BODY(IoLanesOf);
        bool idle = true;
        each_([&idle](const auto& lane) noexcept { idle = idle && lane.idle(); });
        return idle;
    }

    [[nodiscard]] bool quiescent() const noexcept override {
        TASTY_SEAT_BODY(IoLanesOf);
        bool quiet = true;
        each_([&quiet](const auto& lane) noexcept { quiet = quiet && lane.quiescent(); });
        return quiet;
    }

    [[nodiscard]] bool may_stop() const noexcept override {
        TASTY_SEAT_BODY(IoLanesOf);
        return lanes_.disk_lane.may_stop();
    }

    [[nodiscard]] infra::ParkTimeout poll_period() const noexcept override {
        TASTY_SEAT_BODY(IoLanesOf);
        infra::ParkTimeout period = infra::kForever;
        each_([&period](const auto& lane) noexcept {
            period = infra::sooner_of(period, lane.poll_period());
        });
        return period;
    }

    void on_pause() noexcept override {
        TASTY_SEAT_BODY(IoLanesOf);
        each_([](auto& lane) noexcept { lane.on_pause(); });
    }

    void on_resume() noexcept override {
        TASTY_SEAT_BODY(IoLanesOf);
        each_([](auto& lane) noexcept { lane.on_resume(); });
    }

    void on_stop() noexcept override {
        TASTY_SEAT_BODY(IoLanesOf);
        each_([](auto& lane) noexcept { lane.on_stop(); });
    }

private:
    void serve_deadline_() noexcept {
        lanes_.discs.serve();
        lanes_.lw_sector.serve(lanes_.discs, saves_of(lanes_.storage));
        lanes_.evt_pump.serve();
        lanes_.ocram_sector.serve(lanes_.discs, saves_of(lanes_.storage));
        lanes_.disk_lane.serve(saves_of(lanes_.storage));
        lanes_.lw_sys.serve();
        lanes_.disk_relays.serve();
        lanes_.share.serve();
        lanes_.storage.serve();
    }

    void serve_bulk_() noexcept {
        lanes_.window_jobs.serve();
        lanes_.save_relay.serve();
        if (lanes_.save_states)
            lanes_.save_states->serve();
        lanes_.ui_writes.serve();
        lanes_.doc_reads.serve();
        lanes_.keeper.serve();
    }

    template <class F>
    void each_deadline_(F&& f) const noexcept {
        f(lanes_.discs);
        f(lanes_.lw_sector);
        f(lanes_.evt_pump);
        f(lanes_.ocram_sector);
        f(lanes_.disk_lane);
        f(lanes_.lw_sys);
        f(lanes_.disk_relays);
        f(lanes_.share);
        f(lanes_.storage);
    }

    template <class F>
    void each_(F&& f) const noexcept {
        f(lanes_.discs);
        f(lanes_.lw_sector);
        f(lanes_.evt_pump);
        f(lanes_.ocram_sector);
        f(lanes_.disk_lane);
        f(lanes_.lw_sys);
        f(lanes_.window_jobs);
        f(lanes_.disk_relays);
        f(lanes_.save_relay);
        if (lanes_.save_states)
            f(*lanes_.save_states);
        f(lanes_.ui_writes);
        f(lanes_.doc_reads);
        f(lanes_.keeper);
        f(lanes_.share);
        f(lanes_.storage);
    }

    const Set lanes_;
};

using IoLanes = IoLanesOf<IoLaneSet>;

}
