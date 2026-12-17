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

bool VideoOutputPane::do_shown(const StatusPaneParts&, VidItem, PaneUnit) const {
    return true;
}

auto VideoOutputPane::do_line(const StatusPaneParts& parts, VidItem item, PaneUnit) const -> Line {
    const std::optional<app::VideoPumpStats> none{};
    const std::optional<app::VideoPumpStats>& stats = parts.ctx().status_port
        ? parts.ctx().status_port->video()
        : none;
    const std::string unavailable = parts.unanswered(false);
    switch (item) {
        case VidItem::Core:
            return Line{.label = "Core mode", .value = unavailable};
        case VidItem::Output: {
            if (!stats)
                return Line{.label = "Output mode", .value = parts.unanswered(parts.port_wired())};
            std::string value = "Preset";
            if (stats->last_mode_index == app::kVideoModeIndexNever)
                value = "Not set";
            if (stats->last_mode_index == app::kVideoModeIndexCustom)
                value = "Custom";
            if (stats->last_fpix_khz != 0)
                value += ", " + digits(stats->last_fpix_khz) + " kHz";
            return Line{.label = "Output mode", .value = std::move(value)};
        }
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
                .value = parts.ctx().filters
                    ? std::string{parts.ctx().filters->direct_video() ? kOn : kOff}
                    : unavailable
            };
        case VidItem::Filter: {
            using VFilter = app::VideoFilterDesk::VFilter;
            return Line{
                .label = "Filter",
                .value = parts.ctx().filters && parts.ctx().filters->available()
                    ? std::string{filter_file_value(parts.ctx().filters->slot_file(VFilter::Horz))}
                    : unavailable
            };
        }
        case VidItem::Transmitter:
            return Line{
                .label = "HDMI transmitter",
                .value = stats ? std::string{transmitter_word(*stats)}
                               : parts.unanswered(parts.port_wired())
            };
    }
    return Line{};
}

}
