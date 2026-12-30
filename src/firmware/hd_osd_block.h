// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "app/hd/hd_flip_slot.h"
#include "app/hd/hd_osd_ask.h"
#include "app/hd/hd_osd_main.h"
#include "app/hd/hd_osd_status.h"
#include "app/hd/hd_renderer.h"
#include "boot_parts.h"
#include "infra/error.h"
#include "infra/xthread/park_fds.h"
#include "infra/xthread/polled.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/park_wake.h"
#include "latched_seats.h"
#include "main_cx.h"
#include "open_verdict.h"
#include "seat_stops.h"
#include "os/clock.h"
#include "svc/config_snapshot.h"

namespace mister::fw {

[[nodiscard]] app::hd::HdRenderKnobs hd_render_knobs_of(const svc::ConfigSnapshot& c) noexcept;

struct HdOsdBlockWires {
    TASTY_SEAT_EXEMPT(boot);

    explicit HdOsdBlockWires(xthread::WakeRef<SeatTag::HdOsd> hd_wake) noexcept
        : hd_flips_(xthread::Polled{}, hd_wake) {}

    app::hd::HdOsdAskCell hd_ask_{};
    app::hd::HdOsdStatusCell hd_status_{};
    app::hd::HdFlipChannel hd_flips_;
};

class HdOsdBlock {
    TASTY_SEAT_EXEMPT(boot);

public:
    HdOsdBlock(
        const BootParts& plat,
        const os::IClock& clock,
        HdOsdBlockWires& wires,
        xthread::WakeRef<SeatTag::HdOsd> hd_wake,
        SeatStops& stops,
        OpenVerdict& verdict
    );
    HdOsdBlock(const HdOsdBlock&) = delete;
    HdOsdBlock& operator=(const HdOsdBlock&) = delete;

    void latch(const svc::ConfigSnapshot& c) noexcept;
    [[nodiscard]] std::optional<app::hd::HdOsdMain> make_main(const MainCx& cx) noexcept;

    [[nodiscard]] HdSeat seat() const noexcept {
        return hd_raster_ && hd_fds_ ? HdSeat::Bound : HdSeat::Absent;
    }

    HdOsdBlockWires& wires_;
    std::optional<xthread::SeatParkFds<SeatTag::HdOsd>> hd_fds_{};

    bool hd_raster_ = false;
    app::hd::HdRenderer hd_renderer_;

private:
    std::optional<app::hd::HdRenderer::Frame> map_frame_(
        const BootParts& plat,
        OpenVerdict& verdict
    ) noexcept;
};

}
