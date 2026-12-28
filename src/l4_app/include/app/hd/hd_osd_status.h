// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <type_traits>

#include "app/hd/hd_frame_rate.h"
#include "app/hd/hd_visible_window.h"
#include "app/lat_stat.h"
#include "app/log_clock.h"
#include "app/picture_row.h"
#include "infra/json_out.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/telemetry.h"
#include "infra/tally.h"
#include "svc/types.h"

namespace mister::app::hd {

struct HdOsdStatus {
    TASTY_SEAT_EXEMPT(boot);

    enum class State : std::uint8_t { Off, Ready, Showing, Failed };
    enum class Fail : std::uint8_t { None, NoSlotWindow, RasterInit, PortStuck, Deadline };
    enum class Badge : std::uint8_t { Unknown, Running, Paused };
    enum class SlotsMapping : std::uint8_t { DevMem, Uio, Fbdev };

    State state = State::Off;
    Fail fail = Fail::None;
    Badge badge = Badge::Unknown;
    HdFrameRate fps{};
    infra::Tally skipped{};
    LatStat render_us{};
    LatStat copy_us{};
    LatStat sample_us{};
    LatStat read_us{};
    LatStat scale_us{};
    std::uint16_t backdrop_w = 0;
    PictureRows backdrop_h{};
    std::uint16_t stride_mib = 0;
    bool lowlat = false;

    SlotsMapping slots_map = SlotsMapping::DevMem;

    bool scaler_uio = false;

    infra::Tally bd_same{};
    LatStat panel_us{};

    HdVisibleWindow window{};
    LatStat bd_us{};

    LatStat flush_us{};
    infra::Tally flush_fails{};
};

static_assert(std::is_trivially_copyable_v<HdOsdStatus>);
static_assert(std::is_nothrow_default_constructible_v<HdOsdStatus>);

constexpr void to_json(infra::JsonOut& o, const HdOsdStatus& s) noexcept {

    constexpr unsigned kSlotsMapped = 1, kScalerMapped = 2, kSlotsWriteCombined = 4;
    o.field("state", s.state);
    o.field("fail", s.fail);
    o.field("badge", s.badge);
    o.field("fps", s.fps);
    o.field("skipped", s.skipped);
    o.field("render_us", s.render_us.last.count());
    o.field("render_us_max", s.render_us.max.count());
    o.field("copy_us", s.copy_us.last.count());
    o.field("copy_us_max", s.copy_us.max.count());
    o.field("sample_us", s.sample_us.last.count());
    o.field("sample_us_max", s.sample_us.max.count());
    o.field("read_us", s.read_us.last.count());
    o.field("read_us_max", s.read_us.max.count());
    o.field("scale_us", s.scale_us.last.count());
    o.field("scale_us_max", s.scale_us.max.count());
    o.field("bw", s.backdrop_w);
    o.field("bh", s.backdrop_h);
    o.field("stride_mib", s.stride_mib);
    o.field("lowlat", s.lowlat);
    const bool slots_uio = s.slots_map == HdOsdStatus::SlotsMapping::Uio;
    const bool slots_wc = s.slots_map == HdOsdStatus::SlotsMapping::Fbdev;
    o.field(
        "uio",
        (slots_uio ? kSlotsMapped : 0u)
            | (s.scaler_uio ? kScalerMapped : 0u)
            | (slots_wc ? kSlotsWriteCombined : 0u)
    );
    o.field("bd_same", s.bd_same);
    o.field("panel_us", s.panel_us.last.count());
    o.field("panel_us_max", s.panel_us.max.count());
    o.field("ask_us_min", s.window.ask_us_min.count());
    o.field("ask_us", s.window.ask_us_p50.count());
    o.field("ask_us_max", s.window.ask_us_max.count());
    o.field("ask_n", s.window.ask_count);
    o.field("inplace", s.window.inplace);
    o.field("flips", s.window.flips);
    o.field("bd_frames", s.window.bd_frames);
    o.field("bd_us", s.bd_us.last.count());
    o.field("bd_us_max", s.bd_us.max.count());
    o.field("copy_kb", s.window.copy_kb);
    o.field("flush_us", s.flush_us.last.count());
    o.field("flush_us_max", s.flush_us.max.count());
    o.field("flush_fail", s.flush_fails);
}

using HdOsdStatusCell = xthread::Telemetry<HdOsdStatus, SeatTag::HdOsd>;

}
