// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/settings/front_end_bg_sheet_plan.h"

#include "app/hd/page_description.h"
#include "ui/hd_plan_inputs.h"
#include "ui/page_context.h"
#include "ui/settings/front_end_bg_row.h"

namespace mister::ui {

FrontEndBgSheetPlan::FrontEndBgSheetPlan(const HdPlanInputs& in) : door_(in.ctx) {
    TASTY_SEAT_BODY(FrontEndBgSheetPlan);
    for (const app::hd::FrontEndBg mode : app::hd::kFrontEndBgs) {
        owned_.push_back(std::make_unique<ModeRow>(*this, mode));
        refs_.emplace_back(*owned_.back());
    }
}

PageId FrontEndBgSheetPlan::id() const {
    TASTY_SEAT_BODY(FrontEndBgSheetPlan);
    return PageId::HdBackgroundSheet;
}

std::string_view FrontEndBgSheetPlan::title() const {
    TASTY_SEAT_BODY(FrontEndBgSheetPlan);
    return kFrontEndBgTitle;
}

std::span<const std::reference_wrapper<IRow>> FrontEndBgSheetPlan::rows() const {
    TASTY_SEAT_BODY(FrontEndBgSheetPlan);
    return refs_;
}

Footnote FrontEndBgSheetPlan::footnote(const IRow&) const {
    TASTY_SEAT_BODY(FrontEndBgSheetPlan);
    return door_.footnote();
}

std::optional<RowKey> FrontEndBgSheetPlan::preferred_focus() const noexcept {
    TASTY_SEAT_BODY(FrontEndBgSheetPlan);
    if (!offered_())
        return std::nullopt;
    return key_of_(door_.chosen());
}

infra::Tally FrontEndBgSheetPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(FrontEndBgSheetPlan);
    return refusals_;
}

RowKey FrontEndBgSheetPlan::key_of_(app::hd::FrontEndBg mode) noexcept {
    return RowKey::in_space(RowKeySpace::Slot, RowKey::Ordinal::of_enum(mode));
}

bool FrontEndBgSheetPlan::offered_() const noexcept {
    TASTY_SEAT_BODY(FrontEndBgSheetPlan);
    return door_.why().empty();
}

std::optional<RowKey> FrontEndBgSheetPlan::ModeRow::key() const {
    TASTY_SEAT_BODY(ModeRow);
    return key_of_(mode_);
}

app::hd::PageDescription::Row FrontEndBgSheetPlan::ModeRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(ModeRow);
    app::hd::PageDescription::Row row{};
    row.kind = app::hd::PageDescription::RowKind::Value;
    (void)row.label.assign(front_end_bg_label(mode_));
    row.enabled = plan_.offered_();
    if (row.enabled && plan_.door_.chosen() == mode_)
        (void)row.value.assign(app::hd::PageDescription::Row::kInForce);
    return row;
}

Transition FrontEndBgSheetPlan::ModeRow::select(const RowCx&) {
    TASTY_SEAT_BODY(ModeRow);
    if (!plan_.door_.choose(mode_)) {
        plan_.refusals_.add();
        return Transition{};
    }
    return Transition::pop();
}

}
