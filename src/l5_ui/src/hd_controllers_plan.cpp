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
    if (!in.ctx.identity)
        return {};
    const std::optional<app::SessionIdentity> id = in.ctx.identity->copy();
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

HdControllersPlan::HdControllersPlan(const HdPlanInputs& in)
    : access_(in.ctx.settings, in.ctx.clock, in.ctx.launches.confirm),
      define_label_(define_label_of(in)) {
    TASTY_SEAT_BODY(HdControllersPlan);
    for (const SettingLayoutRow& r : kSettingLayout) {
        if (r.group != SettingGroup::Controllers)
            continue;
        if (r.kind == SettingLayoutRow::Kind::Page && r.page == PageId::JoyMap) {

            if (in.ctx.controllers)
                owned_.push_back(std::make_unique<HdPushRow>(define_row_of(r, define_label_)));
        } else if (std::unique_ptr<IRow> row = settings_row_for(r)) {
            owned_.push_back(std::move(row));
        }
    }
    for (const std::unique_ptr<IRow>& row : owned_)
        refs_.emplace_back(*row);
}

PageId HdControllersPlan::id() const {
    TASTY_SEAT_BODY(HdControllersPlan);
    return PageId::HdControllers;
}

std::string_view HdControllersPlan::title() const {
    TASTY_SEAT_BODY(HdControllersPlan);
    return group_info(SettingGroup::Controllers).title;
}

std::span<const std::reference_wrapper<IRow>> HdControllersPlan::rows() const {
    TASTY_SEAT_BODY(HdControllersPlan);
    return refs_;
}

RowCx HdControllersPlan::row_cx() const {
    TASTY_SEAT_BODY(HdControllersPlan);
    return RowCx{.settings = infra::OptRef<ISettingHost>{host_}};
}

Footnote HdControllersPlan::footnote(const IRow& focused) const {
    TASTY_SEAT_BODY(HdControllersPlan);
    return access_.footnote(focused);
}

infra::Tally HdControllersPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdControllersPlan);
    return refusals_.sum(access_.refusals());
}

ISettingHost::Shown HdControllersPlan::shown(svc::SettingId id) const {
    TASTY_SEAT_BODY(HdControllersPlan);
    return access_.shown(id);
}

void HdControllersPlan::step(svc::SettingId id, CycleDir dir) {
    TASTY_SEAT_BODY(HdControllersPlan);
    access_.step(id, dir);
}

Transition HdControllersPlan::open(svc::SettingId id) {
    TASTY_SEAT_BODY(HdControllersPlan);
    return access_.open(id);
}

void HdControllersPlan::refuse() {
    TASTY_SEAT_BODY(HdControllersPlan);
    refusals_.add();
}

void HdControllersPlan::set(svc::SettingId id, const svc::SettingEdit& edit) {
    TASTY_SEAT_BODY(HdControllersPlan);
    (void)access_.write(id, edit);
}

}
