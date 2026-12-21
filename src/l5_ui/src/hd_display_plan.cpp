// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_display_plan.h"

#include <array>
#include <utility>

#include "app/hd/hd_themes.h"
#include "app/ui_request.h"
#include "ui/row_cx.h"
#include "ui/settings/front_end_bg_door.h"
#include "ui/settings/front_end_bg_row.h"
#include "ui/settings/setting_group.h"
#include "ui/settings/setting_layout.h"
#include "ui/settings/setting_row.h"
#include "ui/settings/setting_words.h"
#include "ui/settings/settings_plan.h"
#include "ui/settings/status_setting_rows.h"
#include "ui/hd_plan_inputs.h"
#include "ui/osd_style_preference.h"
#include "ui/page_ask.h"
#include "ui/page_context.h"
#include "infra/tally.h"

namespace mister::ui {
namespace {

constexpr std::array<std::string_view, 4> kHdMenuOffBody{
    "Turn the HD menu off?",
    "The classic menu opens next time.",
    "To return: System > Use HD OSD,",
    "or hold the menu button 6 s for Rescue.",
};

HdAskRow::Spec style_spec(IHdAction& action, infra::OptRef<ConfirmLaunch> confirm) {
    HdAskRow::Spec s{
        .label = words_of(svc::SettingId::OsdStyle).label,
        .body = kHdMenuOffBody,
        .action = action,
        .confirm = confirm
    };
    (void)s.value.assign("On");
    return s;
}

constexpr std::array<app::HdLookField, 4> kLookFields{
    app::HdLookField::Layout,
    app::HdLookField::Colors,
    app::HdLookField::GameDisplay,
    app::HdLookField::Opacity
};

constexpr svc::SettingNumber kUnsetLook{0xFF};

std::optional<app::HdLookField> look_field_of(svc::SettingId id) noexcept {
    for (const app::HdLookField f : kLookFields) {
        if (app::setting_of(f) == id)
            return f;
    }
    return std::nullopt;
}

}

HdDisplayPlan::HdDisplayPlan(const HdPlanInputs& in)
    : ctx_(in.ctx),
      style_(in.style),
      access_(in.ctx.settings, in.ctx.clock, in.ctx.launches.confirm),
      style_row_(style_spec(menu_off_, in.ctx.launches.confirm)) {
    TASTY_SEAT_BODY(HdDisplayPlan);
    refs_.emplace_back(style_row_);
    for (const SettingLayoutRow& r : kSettingLayout) {
        if (r.group != SettingGroup::MenuLook)
            continue;
        if (r.kind == SettingLayoutRow::Kind::Key && r.key == svc::SettingId::OsdStyle)
            continue;
        std::unique_ptr<IRow> row = r.kind == SettingLayoutRow::Kind::Status
            ? status_setting_row(r.status, in.ctx)
            : settings_row_for(r);
        if (row) {
            refs_.emplace_back(*row);
            owned_.push_back(std::move(row));
        }
    }
    if (!in.ctx.launches.confirm)
        refusals_.add();
    follow_settings_();
}

PageId HdDisplayPlan::id() const {
    TASTY_SEAT_BODY(HdDisplayPlan);
    return PageId::HdDisplay;
}

std::string_view HdDisplayPlan::title() const {
    TASTY_SEAT_BODY(HdDisplayPlan);
    return group_info(SettingGroup::MenuLook).title;
}

std::span<const std::reference_wrapper<IRow>> HdDisplayPlan::rows() const {
    TASTY_SEAT_BODY(HdDisplayPlan);
    return refs_;
}

RowCx HdDisplayPlan::row_cx() const {
    TASTY_SEAT_BODY(HdDisplayPlan);
    return RowCx{.settings = infra::OptRef<ISettingHost>{host_}};
}

void HdDisplayPlan::refresh(const SystemFacts&, const SessionFacts&) {
    TASTY_SEAT_BODY(HdDisplayPlan);
    follow_settings_();
}

Footnote HdDisplayPlan::footnote(const IRow& focused) const {
    TASTY_SEAT_BODY(HdDisplayPlan);
    if (focused.key() == front_end_bg_row_key())
        return FrontEndBgDoor{ctx_}.footnote();
    return access_.footnote(focused);
}

infra::Tally HdDisplayPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdDisplayPlan);
    return refusals_.sum(access_.refusals());
}

infra::Tally HdDisplayPlan::commands_published() const noexcept {
    TASTY_SEAT_BODY(HdDisplayPlan);
    return published_;
}

app::HdLook HdDisplayPlan::effective_look_() const {
    TASTY_SEAT_BODY(HdDisplayPlan);
    app::HdLook look = style_.look();
    if (!access_.present())
        return look;
    for (const app::HdLookField f : kLookFields) {
        const std::optional<svc::SettingNumber> n = access_.current(app::setting_of(f)).as_number();
        const std::optional<std::uint8_t> byte = n ? n->byte() : std::nullopt;
        if (!byte || *n == kUnsetLook)
            continue;
        look = app::hd_look_with(look, f, *byte);
    }
    return look;
}

void HdDisplayPlan::follow_settings_() {
    TASTY_SEAT_BODY(HdDisplayPlan);
    const app::HdLook want = effective_look_();
    for (const app::HdLookField f : kLookFields) {
        const std::uint8_t byte = app::hd_look_get(want, f);
        if (byte != app::hd_look_get(style_.look(), f))
            style_.choose_look(f, byte);
    }
}

ISettingHost::Shown HdDisplayPlan::shown(svc::SettingId id) const {
    TASTY_SEAT_BODY(HdDisplayPlan);
    Shown out = access_.shown(id);
    const std::optional<app::HdLookField> field = look_field_of(id);
    if (!field)
        return out;
    (void)out.value.assign(app::hd::hd_look_choice_name(*field, effective_look_()));
    out.steps = out.enabled;
    return out;
}

void HdDisplayPlan::step(svc::SettingId id, CycleDir dir) {
    TASTY_SEAT_BODY(HdDisplayPlan);
    const std::optional<app::HdLookField> field = look_field_of(id);
    if (!field) {
        access_.step(id, dir);
        return;
    }
    const app::HdLook look = effective_look_();
    const std::uint8_t next = app::hd::hd_look_step(*field, look, dir);
    if (next == app::hd_look_get(look, *field))
        return;
    if (access_.write(
            id,
            svc::SettingEdit::assign(svc::SettingValue::number(svc::SettingNumber{next}))
        ))
        published_.add();
    follow_settings_();
}

Transition HdDisplayPlan::open(svc::SettingId id) {
    TASTY_SEAT_BODY(HdDisplayPlan);
    if (!look_field_of(id))
        return access_.open(id);
    step(id, CycleDir::Next);
    return Transition{};
}

void HdDisplayPlan::refuse() {
    TASTY_SEAT_BODY(HdDisplayPlan);
    refusals_.add();
}

void HdDisplayPlan::set(svc::SettingId id, const svc::SettingEdit& edit) {
    TASTY_SEAT_BODY(HdDisplayPlan);
    (void)access_.write(id, edit);
}

Transition HdDisplayPlan::HdMenuOffAction::on_yes() {
    TASTY_SEAT_BODY(HdMenuOffAction);
    const svc::SettingValue classic = svc::SettingValue::number(
        svc::SettingNumber::of_enum(app::OsdStyle::Classic)
    );
    if (plan_.access_.write(svc::SettingId::OsdStyle, svc::SettingEdit::assign(classic)))
        plan_.published_.add();
    plan_.style_.choose_classic();
    return Transition::close_all();
}

}
