// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/settings/system_report_row.h"

#include <cstddef>
#include <span>
#include <string>
#include <string_view>

#include "app/recents/ui_write_lane.h"
#include "ui/page_context.h"
#include "ui/settings/system_report.h"

namespace mister::ui {
namespace {

constexpr std::string_view kSaving = "Saving...";
constexpr std::string_view kRefused = "Not saved";
constexpr std::string_view kSavedWord = "Saved ";
constexpr std::string_view kNamePrefix = "system-report-";
constexpr std::string_view kNameSuffix = ".txt";
constexpr char kDirSeparator = '/';

std::string stem_of(std::string_view rel) {
    const std::size_t slash = rel.rfind(kDirSeparator);
    if (slash != std::string_view::npos)
        rel.remove_prefix(slash + 1);
    if (rel.starts_with(kNamePrefix))
        rel.remove_prefix(kNamePrefix.size());
    if (rel.ends_with(kNameSuffix))
        rel.remove_suffix(kNameSuffix.size());
    return std::string{rel};
}

}

std::string SystemReportRow::value_(const PageView& at) const {
    TASTY_SEAT_BODY(SystemReportRow);
    switch (state_) {
        case State::Idle:
            return {};
        case State::Refused:
            return std::string{kRefused};
        case State::Saving:
            break;
    }
    if (!at.ctx.writes)
        return std::string{kRefused};
    if (at.ctx.writes->pending(rel_))
        return std::string{kSaving};
    if (at.ctx.writes->failures() != armed_failures_)
        return std::string{kRefused};
    return saved_;
}

app::hd::PageDescription::Row SystemReportRow::describe(const RowView& cx) const {
    TASTY_SEAT_BODY(SystemReportRow);
    app::hd::PageDescription::Row r{};
    r.kind = app::hd::PageDescription::RowKind::Action;
    r.label = label_;
    r.enabled = cx.at.ctx.writes.has_value();
    (void)r.value.assign(value_(cx.at));
    return r;
}

Transition SystemReportRow::select(const RowCx& cx) {
    TASTY_SEAT_BODY(SystemReportRow);
    if (!cx.at.ctx.writes)
        return Transition{};
    if (state_ == State::Saving && cx.at.ctx.writes->pending(rel_))
        return Transition{};
    const std::string text = SystemReport::compose(cx.at.ctx);
    rel_ = SystemReport::file_rel(cx.at.ctx);
    armed_failures_ = cx.at.ctx.writes->failures();
    const bool armed = cx.at.ctx.writes->arm(rel_, std::as_bytes(std::span{text})).has_value();
    state_ = armed ? State::Saving : State::Refused;
    saved_ = std::string{kSavedWord}.append(stem_of(rel_));
    return Transition{};
}

}
