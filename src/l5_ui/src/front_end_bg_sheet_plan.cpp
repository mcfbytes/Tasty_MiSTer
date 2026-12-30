// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/settings/front_end_bg_sheet_plan.h"

#include "app/hd/page_description.h"
#include "ui/hd_plan_inputs.h"
#include "ui/page_context.h"
#include "ui/settings/front_end_bg_row.h"

namespace mister::ui {

FrontEndBgSheetPlan::FrontEndBgSheetPlan(const HdPlanInputs&) {
    TASTY_SEAT_BODY(FrontEndBgSheetPlan);
    for (const app::hd::FrontEndBg mode : app::hd::kFrontEndBgs)
        list_.add(std::make_unique<FrontEndBgSheetState::ModeRow>(mode));
}

PageId FrontEndBgSheetPlan::id() const {
    TASTY_SEAT_BODY(FrontEndBgSheetPlan);
    return PageId::HdBackgroundSheet;
}

std::string_view FrontEndBgSheetPlan::title() const {
    TASTY_SEAT_BODY(FrontEndBgSheetPlan);
    return kFrontEndBgTitle;
}

Footnote FrontEndBgSheetPlan::row_footnote(RowIndex, const PageView& at) const {
    TASTY_SEAT_BODY(FrontEndBgSheetPlan);
    return state_.door_.footnote(at);
}

std::optional<RowKey> FrontEndBgSheetPlan::preferred_focus(const PageView& at) const noexcept {
    TASTY_SEAT_BODY(FrontEndBgSheetPlan);
    if (!state_.offered_(at))
        return std::nullopt;
    return FrontEndBgSheetState::key_of_(state_.door_.chosen(at));
}

infra::Tally FrontEndBgSheetPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(FrontEndBgSheetPlan);
    return state_.refusals_;
}

RowKey FrontEndBgSheetState::key_of_(app::hd::FrontEndBg mode) noexcept {
    return RowKey::in_space(RowKeySpace::Slot, RowKey::Ordinal::of_enum(mode));
}

bool FrontEndBgSheetState::offered_(const PageView& at) const noexcept {
    TASTY_SEAT_BODY(FrontEndBgSheetState);
    return door_.why(at).empty();
}

std::optional<RowKey> FrontEndBgSheetState::ModeRow::key() const {
    TASTY_SEAT_BODY(ModeRow);
    return key_of_(mode_);
}

app::hd::PageDescription::Row FrontEndBgSheetState::ModeRow::describe(
    const FrontEndBgSheetState& s,
    const RowView& cx
) const {
    TASTY_SEAT_BODY(ModeRow);
    app::hd::PageDescription::Row row{};
    row.kind = app::hd::PageDescription::RowKind::Value;
    (void)row.label.assign(front_end_bg_label(mode_));
    row.enabled = s.offered_(cx.at);
    if (row.enabled && s.door_.chosen(cx.at) == mode_)
        (void)row.value.assign(app::hd::PageDescription::Row::kInForce);
    return row;
}

Transition FrontEndBgSheetState::ModeRow::select(FrontEndBgSheetState& s, const RowCx& cx) {
    TASTY_SEAT_BODY(ModeRow);
    if (!s.door_.choose(mode_, cx.at)) {
        s.refusals_.add();
        return Transition{};
    }
    return Transition::pop();
}

}
