// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/status_panes/link_health_pane.h"

#include <optional>
#include <string>
#include <string_view>

#include "app/core_loading.h"
#include "app/diag_counters.h"
#include "app/link_condition.h"
#include "app/status_demand.h"
#include "ui/page_context.h"
#include "ui/status_panes/pane_unit.h"
#include "ui/status_panes/status_pane_parts.h"
#include "ui/status_port.h"

#include "status_words.h"

namespace mister::ui {

namespace {

std::string link_word(const app::LinkCondition& link) {
    if (link.parked)
        return "Parked";
    switch (link.loading) {
        case app::CoreLoading::Phase::Starting:
            return "Starting";
        case app::CoreLoading::Phase::Feeding:
            return "Loading";
        case app::CoreLoading::Phase::Off:
            break;
    }
    return link.live ? "Live" : "Idle";
}

}

LinkHealthPane::LinkHealthPane(const HdPlanInputs& in)
    : StatusPaneOf(
          in,
          Brief{.title = "Link health", .status = app::StatusDemand::vitals()},
          layout_()
      ) {
    TASTY_SEAT_BODY(LinkHealthPane);
}

auto LinkHealthPane::layout_() -> Layout {
    Layout out;
    for (const LnkItem item :
         {LnkItem::State,
          LnkItem::StaleSteps,
          LnkItem::StartDrops,
          LnkItem::Abandons,
          LnkItem::RefusedEdges,
          LnkItem::RefusedSteps,
          LnkItem::BlockErrors,
          LnkItem::BlockExpired,
          LnkItem::StatusRefusals,
          LnkItem::OffLinkOps,
          LnkItem::RoundTiming,
          LnkItem::RingDrops,
          LnkItem::Deadlines,
          LnkItem::Heartbeat,
          LnkItem::SlowRounds})
        out.add(item);
    return out;
}

bool LinkHealthPane::do_shown(const StatusPaneParts&, LnkItem, PaneUnit, const PageView&) const {
    return true;
}

auto LinkHealthPane::do_line(
    const StatusPaneParts& parts,
    LnkItem item,
    PaneUnit,
    const PageView& at
) const -> Line {
    const std::optional<app::DiagCounters> none{};
    const std::optional<app::DiagCounters>& held = at.ctx.status_port
        ? at.ctx.status_port->link_counters()
        : none;
    const std::string waiting = parts.unanswered(parts.port_wired(at), at);
    const std::string unavailable = parts.unanswered(false, at);
    const auto counted = [&](std::string_view label, auto&& say) {
        return Line{.label = std::string{label}, .value = held ? say(*held) : waiting};
    };
    using Counters = app::DiagCounters;
    switch (item) {
        case LnkItem::State:
            return counted("Link", [](const Counters& c) { return link_word(c.link); });
        case LnkItem::StaleSteps:
            return counted("Stale owner steps", [](const Counters& c) {
                return std::string{c.stale_owner_steps.text().view()};
            });
        case LnkItem::StartDrops:
            return counted("Start answers lost", [](const Counters& c) {
                return std::string{c.start_answer_drops.text().view()};
            });
        case LnkItem::Abandons:
            return counted("Cores abandoned", [](const Counters& c) {
                return std::string{c.core_abandons.text().view()};
            });
        case LnkItem::RefusedEdges:
            return counted("Refused edges", [](const Counters& c) {
                return std::string{c.session_refused_edges.text().view()};
            });
        case LnkItem::RefusedSteps:
            return counted("Refused steps", [](const Counters& c) {
                return std::string{c.core_refused_steps.text().view()};
            });
        case LnkItem::BlockErrors:
            return counted("Block errors", [](const Counters& c) {
                return std::string{c.blk_errors.text().view()};
            });
        case LnkItem::BlockExpired:
            return counted("Block reads expired", [](const Counters& c) {
                return std::string{c.blk_expired.text().view()};
            });
        case LnkItem::StatusRefusals:
            return counted("Status replies refused", [](const Counters& c) {
                return std::string{c.status_reply_refusals.text().view()};
            });
        case LnkItem::OffLinkOps:
            return counted("Off-link ops refused", [](const Counters& c) {
                return std::string{c.off_link_op_refusals.text().view()};
            });
        case LnkItem::RoundTiming:
            return Line{.label = "Round timing", .value = unavailable};
        case LnkItem::RingDrops:
            return Line{.label = "Ring drops", .value = unavailable};
        case LnkItem::Deadlines:
            return Line{.label = "Deadline misses", .value = unavailable};
        case LnkItem::Heartbeat:
            return Line{.label = "Heartbeat stalls", .value = unavailable};
        case LnkItem::SlowRounds:
            return Line{.label = "Slow rounds", .value = unavailable};
    }
    return Line{};
}

}
