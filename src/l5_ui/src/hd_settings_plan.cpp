// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_settings_plan.h"

#include "ui/hd_plan_inputs.h"
#include "ui/hd_rows/hd_push_row.h"
#include "ui/page_context.h"
#include "ui/settings/setting_layout.h"
#include "ui/settings/settings_plan.h"
#include "infra/tally.h"

namespace mister::ui {

app::hd::PageDescription::Row HdSettingsPlan::HdEnterClassicRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(HdEnterClassicRow);
    app::hd::PageDescription::Row r{};
    r.kind = app::hd::PageDescription::RowKind::Submenu;
    (void)r.label.assign("Advanced (classic menu)");
    return r;
}

std::optional<RowKey> HdSettingsPlan::HdEnterClassicRow::key() const {
    TASTY_SEAT_BODY(HdEnterClassicRow);
    return push_row_key(classic_);
}

Transition HdSettingsPlan::HdEnterClassicRow::select(const RowCx&) {
    TASTY_SEAT_BODY(HdEnterClassicRow);
    return Transition::enter_classic();
}

HdSettingsPlan::HdSettingsPlan(const HdPlanInputs& in)
    : access_(in.ctx.settings, in.ctx.clock, in.ctx.launches.confirm),
      advanced_(in.classic) {
    TASTY_SEAT_BODY(HdSettingsPlan);
    for (const SettingLayoutRow& r : kSettingLayout) {
        if (r.group != SettingGroup::Hub)
            continue;
        switch (r.kind) {
            case SettingLayoutRow::Kind::Group:
                owned_.push_back(std::make_unique<SettingGroupRow>(r.sub, state_of_(r.sub)));
                break;
            case SettingLayoutRow::Kind::Page:
                owned_.push_back(
                    std::make_unique<HdPushRow>(
                        HdPushRow::Spec{.label = r.label, .page = r.page, .icon = r.icon}
                    )
                );
                break;
            case SettingLayoutRow::Kind::Key:
            case SettingLayoutRow::Kind::Verb:
            case SettingLayoutRow::Kind::Status:
            case SettingLayoutRow::Kind::Header:
            case SettingLayoutRow::Kind::Separator:
                break;
        }
    }
    for (const std::unique_ptr<IRow>& row : owned_)
        refs_.emplace_back(*row);
    refs_.emplace_back(separator_);
    refs_.emplace_back(advanced_);
}

std::string_view HdSettingsPlan::state_of_(SettingGroup group) {
    TASTY_SEAT_BODY(HdSettingsPlan);
    if (group != SettingGroup::Picture || !access_.present())
        return {};
    state_ = setting_value_label(
        svc::SettingId::VideoMode,
        access_.current(svc::SettingId::VideoMode)
    );
    return state_.view();
}

PageId HdSettingsPlan::id() const {
    TASTY_SEAT_BODY(HdSettingsPlan);
    return PageId::HdSettings;
}

PageFacts HdSettingsPlan::facts() const {
    TASTY_SEAT_BODY(HdSettingsPlan);
    PageFacts f{};
    f.allows_cfg_switch = true;
    return f;
}

std::string_view HdSettingsPlan::title() const {
    TASTY_SEAT_BODY(HdSettingsPlan);
    return "Settings";
}

std::span<const std::reference_wrapper<IRow>> HdSettingsPlan::rows() const {
    TASTY_SEAT_BODY(HdSettingsPlan);
    return refs_;
}

RowCount HdSettingsPlan::pinned() const noexcept {
    TASTY_SEAT_BODY(HdSettingsPlan);
    return RowCount{1};
}

infra::Tally HdSettingsPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdSettingsPlan);
    return refusals_.sum(access_.refusals());
}

}
