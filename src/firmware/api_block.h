// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "api_paths.h"
#include "app/api/api_slot.h"
#include "app/api/api_host.h"
#include "app/api/api_main.h"
#include "app/api/api_notice.h"
#include "app/api/api_session.h"
#include "app/slot_occupancy.h"
#include "app/ui_page_record.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/park_fds.h"
#include "infra/xthread/rt_stats.h"
#include "infra/xthread/park_wake.h"
#include "main_cx.h"
#include "open_verdict.h"
#include "os/clock.h"
#include "reactor/round_timing.h"
#include "seat_stops.h"
#include "seat_wakes.h"
#include "svc/vfs.h"

namespace mister::fw {

struct ApiBlockWires {
    TASTY_SEAT_EXEMPT(boot);

    explicit ApiBlockWires(SeatWakes& wakes) noexcept : channel_(wakes.ui_wake, wakes.api_wake) {}

    app::api::ApiChannel channel_;
    app::api::ApiNoticeLane notices_;
    app::api::ApiSessionCell session_;
};

class ApiBlock {
    TASTY_SEAT_EXEMPT(boot);

public:
    struct Wiring {
        ApiPaths paths;
        ApiBlockWires& wires;
        xthread::WakeRef<SeatTag::Api> api_wake;
        SeatStops& stops;
        const svc::Vfs& vfs;
        const app::SlotOccupancyCell& slots;
        const app::UiPageCell& menu;
        const reactor::RoundTimingCell& timing;
        const xthread::RtStats& stats;
        const os::IClock& clock;
        OpenVerdict& verdict;
    };

    explicit ApiBlock(const Wiring& w) noexcept : w_(w) {}

    ApiBlock(const ApiBlock&) = delete;
    ApiBlock& operator=(const ApiBlock&) = delete;

    void open() noexcept;

    [[nodiscard]] bool is_open() const noexcept { return host_.has_value(); }

    [[nodiscard]] std::optional<app::api::ApiMain> make_main(const MainCx& cx) noexcept;

private:
    Wiring w_;
    std::optional<xthread::SeatParkFds<SeatTag::Api>> fds_;
    std::optional<app::api::ApiHost> host_;
};

}
