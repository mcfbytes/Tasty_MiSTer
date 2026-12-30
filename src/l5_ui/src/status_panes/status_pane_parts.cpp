// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/status_panes/status_pane_parts.h"

#include <optional>
#include <string>
#include <string_view>

#include "ui/connect_text.h"
#include "ui/hd_plan_inputs.h"
#include "ui/page_call.h"
#include "ui/page_context.h"
#include "ui/status_port.h"

namespace mister::ui {

namespace {

using Row = app::hd::PageDescription::Row;

constexpr std::string_view kRevealHelp = "Select shows this value until you leave the page.";
constexpr std::string_view kHideHelp = "Select hides this value again.";

}

StatusPaneParts::StatusPaneParts(const HdPlanInputs& in, Brief brief)
    : brief_(brief),
      wait_(in.at.ctx.clock) {
    TASTY_SEAT_BODY(StatusPaneParts);
}

infra::OptRef<const app::HostVitals> StatusPaneParts::vitals(const PageView& at) const {
    TASTY_SEAT_BODY(StatusPaneParts);
    if (!at.ctx.status_port)
        return {};
    const std::optional<app::HostVitals>& held = at.ctx.status_port->vitals();
    if (!held)
        return {};
    return infra::OptRef<const app::HostVitals>{*held};
}

bool StatusPaneParts::port_wired(const PageView& at) const {
    TASTY_SEAT_BODY(StatusPaneParts);
    return at.ctx.status_port.has_value();
}

std::string StatusPaneParts::unanswered(bool may_arrive, const PageView& at) const {
    TASTY_SEAT_BODY(StatusPaneParts);
    return std::string{wait_.word(may_arrive, at.ctx.clock)};
}

Row StatusPaneParts::describe(const Line& line, RowIndex index, const PageView& at) const {
    std::string value = line.value;
    if (line.private_kind)
        value = privacy_mask_of(at.ctx).shown(*line.private_kind, value, revealed_.contains(index));
    Row row = connect_row(line.kind, line.label, value);
    row.value_icon = line.value_icon;
    return row;
}

void StatusPaneParts::toggle_reveal(const Line& line, RowIndex row, PageCall& at) {
    if (!Revealed::addresses(row))
        return;
    if (!line.private_kind || !privacy_mask_of(at.ctx).masks(*line.private_kind))
        return;
    revealed_ = revealed_.contains(row) ? revealed_.without(row) : revealed_.with(row);
}

Footnote StatusPaneParts::footnote(const Line& line, RowIndex row, const PageView& at) const {
    Footnote note{};
    if (!Revealed::addresses(row))
        return note;
    if (line.private_kind && privacy_mask_of(at.ctx).masks(*line.private_kind))
        (void)note.help.assign(revealed_.contains(row) ? kHideHelp : kRevealHelp);
    return note;
}

}
