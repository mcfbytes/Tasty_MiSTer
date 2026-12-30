// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_controllers_plan.h"

#include <optional>
#include <string>
#include <string_view>

#include "app/identity_latch.h"
#include "app/session_identity.h"
#include "ui/hd_plan_inputs.h"
#include "ui/hd_rows/hd_push_row.h"
#include "ui/page_arg.h"
#include "ui/page_context.h"
#include "ui/row_cx.h"
#include "ui/settings/setting_group.h"
#include "ui/settings/setting_layout.h"
#include "ui/settings/settings_plan.h"
#include "infra/tally.h"

namespace mister::ui {
namespace {

std::string core_name_of(const HdPlanInputs& in) {
    const std::optional<app::SessionIdentity> id = in.at.ctx.identity.copy();
    if (!id)
        return {};
    return std::string(id->core.view());
}

std::string define_label_of(const HdPlanInputs& in) {
    const std::string name = in.front_end ? std::string{} : core_name_of(in);
    return name.empty() ? std::string("Define joystick buttons") : "Define " + name + " buttons";
}

HdPushRow::Spec define_row_of(const SettingLayoutRow& r, std::string_view label) {
    return HdPushRow::Spec{
        .label = label,
        .page = PageId::HdDefineWizard,
        .arg = PageArg{svc::KeyHash{}},
        .icon = r.icon
    };
}

}

HdControllersState::HdControllersState(const HdPlanInputs& in)
    : define_label_(define_label_of(in)) {
    TASTY_SEAT_BODY(HdControllersState);
}

HdControllersPlan::HdControllersPlan(const HdPlanInputs& in) : HdRowPlan<HdControllersState>(in) {
    TASTY_SEAT_BODY(HdControllersPlan);
    for (const SettingLayoutRow& r : kSettingLayout) {
        if (r.group != SettingGroup::Controllers)
            continue;
        if (r.kind == SettingLayoutRow::Kind::Page && r.page == PageId::JoyMap) {
            if (in.at.ctx.controllers)
                list_.add(std::make_unique<HdPushRow>(define_row_of(r, state_.define_label_)));
        } else if (std::unique_ptr<IRow> row = settings_row_for(r)) {
            list_.add(std::move(row));
        }
    }
}

PageId HdControllersPlan::id() const {
    TASTY_SEAT_BODY(HdControllersPlan);
    return PageId::HdControllers;
}

std::string_view HdControllersPlan::title() const {
    TASTY_SEAT_BODY(HdControllersPlan);
    return group_info(SettingGroup::Controllers).title;
}

Footnote HdControllersPlan::row_footnote(RowIndex i, const PageView& at) const {
    TASTY_SEAT_BODY(HdControllersPlan);
    return state_.access_.footnote(row_key(i), at);
}

infra::Tally HdControllersPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdControllersPlan);
    return state_.refusals_.sum(state_.access_.refusals());
}

ISettingHost::Shown HdControllersState::shown(svc::SettingId id, const PageView& at) const {
    TASTY_SEAT_BODY(HdControllersState);
    return access_.shown(id, at);
}

void HdControllersState::step(svc::SettingId id, CycleDir dir, PageCall& at) {
    TASTY_SEAT_BODY(HdControllersState);
    access_.step(id, dir, at);
}

Transition HdControllersState::open(svc::SettingId id, PageCall& at) {
    TASTY_SEAT_BODY(HdControllersState);
    return access_.open(id, at);
}

void HdControllersState::refuse() {
    TASTY_SEAT_BODY(HdControllersState);
    refusals_.add();
}

void HdControllersState::set(svc::SettingId id, const svc::SettingEdit& edit, PageCall& at) {
    TASTY_SEAT_BODY(HdControllersState);
    (void)access_.write(id, edit, at);
}

std::optional<Transition> HdControllersPlan::answer(const PopupAnswer& answer, PageCall& at) {
    TASTY_SEAT_BODY(HdControllersPlan);
    return state_.access_.answer(answer, at);
}

}
