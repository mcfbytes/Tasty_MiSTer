// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/status_panes/video_output_pane.h"

#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "app/status_demand.h"
#include "app/types.h"
#include "app/video_filter_desk.h"
#include "app/video_pump_stats.h"
#include "ui/audio_filter_rows.h"
#include "ui/page_context.h"
#include "ui/settings/settings_port.h"
#include "ui/status_pane.h"
#include "ui/status_panes/pane_unit.h"
#include "ui/status_panes/status_pane_parts.h"
#include "ui/status_port.h"

#include "status_words.h"

namespace mister::ui {

namespace {

std::string_view transmitter_word(const app::VideoPumpStats& stats) {
    if (stats.i2c_breaker_open)
        return "Fault";
    switch (stats.i2c) {
        case app::VideoI2cOutcome::Verified:
            return "OK";
        case app::VideoI2cOutcome::Failed:
        case app::VideoI2cOutcome::Ambiguous:
        case app::VideoI2cOutcome::Noemit:
            return "Fault";
        case app::VideoI2cOutcome::Absent:
            return "Not found";
        case app::VideoI2cOutcome::Present:
        case app::VideoI2cOutcome::Configured:
            return "Starting";
        case app::VideoI2cOutcome::Unwired:
            break;
    }
    return StatusWait::kUnavailable;
}

std::string_view rate_word(const hal::RateFacts& rate) {
    if (!rate.asked)
        return "Off";
    if (rate.way == hal::RateWay::Clock)
        return rate.locked ? "Clock chip, locked" : "Clock chip, locking";
    if (rate.way == hal::RateWay::Genlock)
        return rate.locked ? "Genlock, locked" : "Genlock, locking";
    switch (rate.why) {
        case hal::RateRefusal::VrrOn:
            return "No: VRR is on";
        case hal::RateRefusal::Mode:
            return "No: this video mode";
        case hal::RateRefusal::FrontPorch:
            return "No: no room in mode";
        case hal::RateRefusal::CoreRate:
            return "No: core rate too far";
        case hal::RateRefusal::NoClockChip:
            return "No: no clock chip";
        case hal::RateRefusal::Unknown:
            return "No: unknown reason";
        case hal::RateRefusal::None:
            break;
    }
    return "Starting";
}

}

VideoOutputPane::VideoOutputPane(const HdPlanInputs& in)
    : StatusPaneOf(
          in,
          Brief{.title = "Video output", .status = app::StatusDemand::vitals()},
          layout_()
      ) {
    TASTY_SEAT_BODY(VideoOutputPane);
}

auto VideoOutputPane::layout_() -> Layout {
    Layout out;
    for (const VidItem item :
         {VidItem::Core,
          VidItem::Output,
          VidItem::RateMatch,
          VidItem::Display,
          VidItem::Vrr,
          VidItem::Hdr,
          VidItem::Range,
          VidItem::Direct,
          VidItem::Filter,
          VidItem::Transmitter})
        out.add(item);
    return out;
}

bool VideoOutputPane::do_shown(
    const StatusPaneParts&,
    VidItem item,
    PaneUnit,
    const PageView& at
) const {

    if (item != VidItem::RateMatch)
        return true;
    return at.ctx.settings && at.ctx.settings->rate().offered;
}

auto VideoOutputPane::do_line(
    const StatusPaneParts& parts,
    VidItem item,
    PaneUnit,
    const PageView& at
) const -> Line {
    const std::optional<app::VideoPumpStats> none{};
    const std::optional<app::VideoPumpStats>& stats = at.ctx.status_port
        ? at.ctx.status_port->video()
        : none;
    const std::string unavailable = parts.unanswered(false, at);
    switch (item) {
        case VidItem::Core:
            return Line{.label = "Core mode", .value = unavailable};
        case VidItem::Output: {
            if (!stats)
                return Line{
                    .label = "Output mode",
                    .value = parts.unanswered(parts.port_wired(at), at)
                };
            std::string value = "Preset";
            if (stats->last_mode_index == app::kVideoModeIndexNever)
                value = "Not set";
            if (stats->last_mode_index == app::kVideoModeIndexCustom)
                value = "Custom";
            if (stats->last_fpix_khz != 0)
                value += ", " + digits(stats->last_fpix_khz) + " kHz";
            return Line{.label = "Output mode", .value = std::move(value)};
        }
        case VidItem::RateMatch:
            return Line{
                .label = "Refresh match",
                .value = at.ctx.settings ? std::string{rate_word(at.ctx.settings->rate())}
                                         : unavailable
            };
        case VidItem::Display:
            return Line{.label = "Display", .value = unavailable};
        case VidItem::Vrr:
            return Line{.label = "Variable refresh", .value = unavailable};
        case VidItem::Hdr:
            return Line{.label = "HDR", .value = unavailable};
        case VidItem::Range:
            return Line{.label = "Colour range", .value = unavailable};
        case VidItem::Direct:
            return Line{
                .label = "Direct video",
                .value = at.ctx.filters ? std::string{at.ctx.filters->direct_video() ? kOn : kOff}
                                        : unavailable
            };
        case VidItem::Filter: {
            using VFilter = app::VideoFilterDesk::VFilter;
            return Line{
                .label = "Filter",
                .value = at.ctx.filters && at.ctx.filters->available()
                    ? std::string{filter_file_value(at.ctx.filters->slot_file(VFilter::Horz))}
                    : unavailable
            };
        }
        case VidItem::Transmitter:
            return Line{
                .label = "HDMI transmitter",
                .value = stats ? std::string{transmitter_word(*stats)}
                               : parts.unanswered(parts.port_wired(at), at)
            };
    }
    return Line{};
}

}
