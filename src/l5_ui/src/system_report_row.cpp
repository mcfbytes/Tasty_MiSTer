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

std::string SystemReportRow::value_() const {
    TASTY_SEAT_BODY(SystemReportRow);
    switch (state_) {
        case State::Idle:
            return {};
        case State::Refused:
            return std::string{kRefused};
        case State::Saving:
            break;
    }
    if (!ctx_.writes)
        return std::string{kRefused};
    if (ctx_.writes->pending(rel_))
        return std::string{kSaving};
    if (ctx_.writes->failures() != armed_failures_)
        return std::string{kRefused};
    return saved_;
}

app::hd::PageDescription::Row SystemReportRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(SystemReportRow);
    app::hd::PageDescription::Row r{};
    r.kind = app::hd::PageDescription::RowKind::Action;
    r.label = label_;
    r.enabled = ctx_.writes.has_value();
    (void)r.value.assign(value_());
    return r;
}

Transition SystemReportRow::select(const RowCx&) {
    TASTY_SEAT_BODY(SystemReportRow);
    if (!ctx_.writes)
        return Transition{};
    if (state_ == State::Saving && ctx_.writes->pending(rel_))
        return Transition{};
    const std::string text = SystemReport::compose(ctx_);
    rel_ = SystemReport::file_rel(ctx_);
    armed_failures_ = ctx_.writes->failures();
    const bool armed = ctx_.writes->arm(rel_, std::as_bytes(std::span{text})).has_value();
    state_ = armed ? State::Saving : State::Refused;
    saved_ = std::string{kSavedWord}.append(stem_of(rel_));
    return Transition{};
}

}
