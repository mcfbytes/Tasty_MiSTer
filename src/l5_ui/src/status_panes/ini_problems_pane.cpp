// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/status_panes/ini_problems_pane.h"

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "app/status_demand.h"
#include "infra/indexed_array.h"
#include "svc/config.h"
#include "svc/config/ini_findings.h"
#include "svc/config/setting_id.h"
#include "svc/config/setting_traits.h"
#include "svc/parse_error.h"
#include "ui/page_context.h"
#include "ui/status_panes/pane_unit.h"
#include "ui/status_panes/status_pane_parts.h"
#include "ui/status_port.h"

#include "status_words.h"

namespace mister::ui {

namespace {

std::string_view parse_kind_word(svc::ParseError::Kind kind) {
    switch (kind) {
        case svc::ParseError::Kind::UnknownOption:
            return "Unknown key";
        case svc::ParseError::Kind::NotANumber:
            return "Not a number";
        case svc::ParseError::Kind::OutOfRange:
            return "Out of range";
        case svc::ParseError::Kind::InvalidFormat:
            break;
    }
    return "Bad format";
}

std::string_view finding_word(svc::IniFinding::Kind kind) {
    switch (kind) {
        case svc::IniFinding::Kind::BeforeFirstSection:
            return "before the first section, never read";
        case svc::IniFinding::Kind::OutOfPlace:
            return "a key that cannot act in this section";
        case svc::IniFinding::Kind::ShadowsGlobal:
            return "[*] overrides [MiSTer]";
        case svc::IniFinding::Kind::RepeatedInGlobal:
            return "set again in [MiSTer]";
        case svc::IniFinding::Kind::kCount:
            break;
    }
    return "problem";
}

std::string line_text(svc::IniLineNo line) {
    return std::string{line.text().view()};
}

}

IniProblemsPane::IniProblemsPane(const HdPlanInputs& in)
    : StatusPaneOf(
          in,
          Brief{.title = "INI problems", .status = app::StatusDemand::vitals()},
          layout_()
      ) {
    TASTY_SEAT_BODY(IniProblemsPane);
}

auto IniProblemsPane::layout_() -> Layout {
    Layout out;
    out.add(IniItem::List);
    out.add(IniItem::Unreadable);
    for (std::size_t i = 0; i < svc::kMaxParseErrors; ++i)
        out.add(IniItem::Error, PaneUnit{i});
    for (std::size_t i = 0; i < svc::kMaxIniFindings; ++i)
        out.add(IniItem::Finding, PaneUnit{i});
    out.add(IniItem::Dropped);
    return out;
}

const app::IniProblems* IniProblemsPane::ini_problems_(const PageView& at) const {
    return at.ctx.status_port ? at.ctx.status_port->ini_problems() : nullptr;
}

bool IniProblemsPane::do_shown(
    const StatusPaneParts&,
    IniItem item,
    PaneUnit unit,
    const PageView& at
) const {
    const app::IniProblems* held = ini_problems_(at);
    switch (item) {
        case IniItem::List:
            return true;
        case IniItem::Unreadable:
            return held != nullptr && held->unreadable;
        case IniItem::Error:
            return held != nullptr && unit.below(held->log.count);
        case IniItem::Finding:
            return held != nullptr && unit.below(held->findings.kept().size());
        case IniItem::Dropped:
            return held != nullptr && held->findings.dropped != 0;
    }
    return true;
}

auto IniProblemsPane::do_line(
    const StatusPaneParts& parts,
    IniItem item,
    PaneUnit unit,
    const PageView& at
) const -> Line {
    const app::IniProblems* held = ini_problems_(at);
    if (held == nullptr)
        return Line{.label = "Problem list", .value = parts.unanswered(false, at)};
    switch (item) {
        case IniItem::Unreadable:
            return Line{.label = "The INI file could not be read", .value = "Defaults in use"};
        case IniItem::Error: {
            const svc::ParseError& error = infra::at_index(std::span{held->log.errors}, unit);
            return Line{
                .label = std::string{error.text.view()},
                .value = std::string{parse_kind_word(error.kind)}
            };
        }
        case IniItem::Finding: {
            const svc::IniFinding& found = infra::at_index(held->findings.rows, unit);
            std::string label = "Line " + line_text(found.line);
            if (!found.section.empty())
                label += ", [" + std::string{found.section.view()} + "]";
            label += ": ";
            label += finding_word(found.kind);
            const bool names_key = found.key != svc::SettingId::kCount;
            return Line{
                .label = std::move(label),
                .value = names_key ? std::string{svc::traits_of(found.key).ini_key} : std::string{}
            };
        }
        case IniItem::Dropped:
            return Line{
                .label = "More problems than fit here",
                .value = digits(held->findings.dropped) + " not shown"
            };
        case IniItem::List:
            break;
    }
    return Line{
        .label = "Problem list",
        .value = held->none() ? std::string{kNone} : std::string{held->total_text().view()}
    };
}

}
