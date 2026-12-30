// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/status_panes/menu_renderer_pane.h"

#include <optional>
#include <string>
#include <string_view>

#include "app/hd/hd_osd_status.h"
#include "app/hd/hd_renderer_fault.h"
#include "app/lat_stat.h"
#include "app/status_demand.h"
#include "ui/page_context.h"
#include "ui/status_panes/pane_unit.h"
#include "ui/status_panes/status_pane_parts.h"
#include "ui/status_port.h"

#include "status_words.h"

namespace mister::ui {

namespace {

constexpr std::string_view kUs = " us";
constexpr std::string_view kSlash = " / ";

std::string_view state_word(app::hd::HdOsdStatus::State state) {
    switch (state) {
        case app::hd::HdOsdStatus::State::Off:
            return kOff;
        case app::hd::HdOsdStatus::State::Ready:
            return "Ready";
        case app::hd::HdOsdStatus::State::Showing:
            return "Showing";
        case app::hd::HdOsdStatus::State::Failed:
            break;
    }
    return "Failed";
}

std::string_view fail_word(app::hd::HdOsdStatus::Fail fail) {
    switch (fail) {
        case app::hd::HdOsdStatus::Fail::None:
            return kNone;
        case app::hd::HdOsdStatus::Fail::NoSlotWindow:
            return "Does not fit this mode";
        case app::hd::HdOsdStatus::Fail::RasterInit:
            return "Renderer start failed";
        case app::hd::HdOsdStatus::Fail::PortStuck:
            return "Port stuck";
        case app::hd::HdOsdStatus::Fail::Deadline:
            break;
    }
    return "Deadline missed";
}

std::string_view mapping_word(app::hd::HdOsdStatus::SlotsMapping mapping) {
    switch (mapping) {
        case app::hd::HdOsdStatus::SlotsMapping::DevMem:
            return "Memory device";
        case app::hd::HdOsdStatus::SlotsMapping::Uio:
            return "UIO";
        case app::hd::HdOsdStatus::SlotsMapping::Fbdev:
            break;
    }
    return "Framebuffer";
}

std::string timing_text(const app::LatStat& stat) {
    std::string out = digits(stat.last.count());
    out += kSlash;
    out += digits(stat.max.count());
    out += kUs;
    return out;
}

}

MenuRendererPane::MenuRendererPane(const HdPlanInputs& in)
    : StatusPaneOf(
          in,
          Brief{.title = "Menu renderer", .status = app::StatusDemand::vitals()},
          layout_()
      ) {
    TASTY_SEAT_BODY(MenuRendererPane);
}

auto MenuRendererPane::layout_() -> Layout {
    Layout out;
    for (const RenItem item :
         {RenItem::State,
          RenItem::Failure,
          RenItem::FrameRate,
          RenItem::Skipped,
          RenItem::Render,
          RenItem::Copy,
          RenItem::Panel,
          RenItem::Slots,
          RenItem::LowLatency})
        out.add(item);
    return out;
}

bool MenuRendererPane::do_shown(
    const StatusPaneParts&,
    RenItem item,
    PaneUnit,
    const PageView& at
) const {
    if (item != RenItem::Failure)
        return true;
    const std::optional<app::hd::HdOsdStatus> none{};
    const std::optional<app::hd::HdOsdStatus>& osd = at.ctx.status_port
        ? at.ctx.status_port->osd_status()
        : none;
    return osd && osd->fail != app::hd::HdOsdStatus::Fail::None;
}

auto MenuRendererPane::do_line(
    const StatusPaneParts& parts,
    RenItem item,
    PaneUnit,
    const PageView& at
) const -> Line {
    const std::optional<app::hd::HdOsdStatus> none{};
    const std::optional<app::hd::HdOsdStatus>& held = at.ctx.status_port
        ? at.ctx.status_port->osd_status()
        : none;
    const std::string waiting = parts.unanswered(parts.port_wired(at), at);
    const auto reported = [&](std::string_view label, auto&& say) {
        return Line{.label = std::string{label}, .value = held ? say(*held) : waiting};
    };
    using Status = app::hd::HdOsdStatus;
    switch (item) {
        case RenItem::State:
            return reported("State", [](const Status& s) {
                return std::string{state_word(s.state)};
            });
        case RenItem::Failure: {

            const bool unfit = held
                && app::hd::hd_fail_row(held->fail).sort == app::hd::HdFailClass::DoesNotFit;
            return reported(unfit ? "Note" : "Failure", [](const Status& s) {
                return std::string{fail_word(s.fail)};
            });
        }
        case RenItem::FrameRate:
            return reported("Frame rate", [](const Status& s) {
                return std::string{s.fps.text().view()} + " fps";
            });
        case RenItem::Skipped:
            return reported("Skipped frames", [](const Status& s) {
                return std::string{s.skipped.text().view()};
            });
        case RenItem::Render:
            return reported("Render time", [](const Status& s) {
                return timing_text(s.render_us);
            });
        case RenItem::Copy:
            return reported("Copy time", [](const Status& s) { return timing_text(s.copy_us); });
        case RenItem::Panel:
            return reported("Panel time", [](const Status& s) { return timing_text(s.panel_us); });
        case RenItem::Slots:
            return reported("Slots window", [](const Status& s) {
                return std::string{mapping_word(s.slots_map)};
            });
        case RenItem::LowLatency:
            return reported("Low latency", [](const Status& s) {
                return std::string{s.lowlat ? kOn : kOff};
            });
    }
    return Line{};
}

}
