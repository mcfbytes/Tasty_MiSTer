// SPDX-License-Identifier: GPL-3.0-or-later
#include "infra/opt_ref.h"
#include "ui/hd_rows/hd_ask_of.h"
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

HdAskRow::Spec style_spec(bool offered) {
    HdAskRow::Spec s{
        .label = words_of(svc::SettingId::OsdStyle).label,
        .body = kHdMenuOffBody,
        .offered = offered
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

HdDisplayState::HdDisplayState(const HdPlanInputs&) {
    TASTY_SEAT_BODY(HdDisplayState);
}

HdDisplayPlan::HdDisplayPlan(const HdPlanInputs& in) : HdRowPlan<HdDisplayState>(in) {
    TASTY_SEAT_BODY(HdDisplayPlan);
    list_.add(
        std::make_unique<HdAskOf<HdDisplayState, HdDisplayState::HdMenuOffAction>>(
            style_spec(in.at.ctx.launches.confirm.has_value())
        )
    );
    for (const SettingLayoutRow& r : kSettingLayout) {
        if (r.group != SettingGroup::MenuLook)
            continue;
        if (r.kind == SettingLayoutRow::Kind::Key && r.key == svc::SettingId::OsdStyle)
            continue;
        std::unique_ptr<IRow> row = r.kind == SettingLayoutRow::Kind::Status
            ? status_setting_row(r.status, in.at.ctx)
            : settings_row_for(r);
        if (row)
            list_.add(std::move(row));
    }
    if (!in.at.ctx.launches.confirm)
        state_.refusals_.add();
    state_.follow_settings_(in.at);
}

PageId HdDisplayPlan::id() const {
    TASTY_SEAT_BODY(HdDisplayPlan);
    return PageId::HdDisplay;
}

std::string_view HdDisplayPlan::title() const {
    TASTY_SEAT_BODY(HdDisplayPlan);
    return group_info(SettingGroup::MenuLook).title;
}

void HdDisplayPlan::refresh(PageCall& at) {
    TASTY_SEAT_BODY(HdDisplayPlan);
    state_.follow_settings_(at);
}

Footnote HdDisplayPlan::row_footnote(RowIndex i, const PageView& at) const {
    TASTY_SEAT_BODY(HdDisplayPlan);
    const std::optional<RowKey> key = row_key(i);
    if (key == front_end_bg_row_key())
        return FrontEndBgDoor{}.footnote(at);
    return state_.access_.footnote(key, at);
}

infra::Tally HdDisplayPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdDisplayPlan);
    return state_.refusals_.sum(state_.access_.refusals());
}

app::HdLook HdDisplayState::effective_look_(const PageView& at) const {
    TASTY_SEAT_BODY(HdDisplayState);
    app::HdLook look = at.menu.style.look();
    if (!access_.present(at))
        return look;
    for (const app::HdLookField f : kLookFields) {
        const std::optional<svc::SettingNumber> n = access_.current(app::setting_of(f), at)
                                                        .as_number();
        const std::optional<std::uint8_t> byte = n ? n->byte() : std::nullopt;
        if (!byte || *n == kUnsetLook)
            continue;
        look = app::hd_look_with(look, f, *byte);
    }
    return look;
}

void HdDisplayState::follow_settings_(PageCall& at) {
    TASTY_SEAT_BODY(HdDisplayState);
    const app::HdLook want = effective_look_(at.view());
    for (const app::HdLookField f : kLookFields) {
        const std::uint8_t byte = app::hd_look_get(want, f);
        if (byte != app::hd_look_get(at.menu.style.look(), f))
            at.menu.style.choose_look(f, byte);
    }
}

ISettingHost::Shown HdDisplayState::shown(svc::SettingId id, const PageView& at) const {
    TASTY_SEAT_BODY(HdDisplayState);
    Shown out = access_.shown(id, at);
    const std::optional<app::HdLookField> field = look_field_of(id);
    if (!field)
        return out;
    (void)out.value.assign(app::hd::hd_look_choice_name(*field, effective_look_(at)));
    out.steps = out.enabled;
    return out;
}

void HdDisplayState::step(svc::SettingId id, CycleDir dir, PageCall& at) {
    TASTY_SEAT_BODY(HdDisplayState);
    const std::optional<app::HdLookField> field = look_field_of(id);
    if (!field) {
        access_.step(id, dir, at);
        return;
    }
    const app::HdLook look = effective_look_(at.view());
    const std::uint8_t next = app::hd::hd_look_step(*field, look, dir);
    if (next == app::hd_look_get(look, *field))
        return;
    (void)access_.write(
        id,
        svc::SettingEdit::assign(svc::SettingValue::number(svc::SettingNumber{next})),
        at
    );
    follow_settings_(at);
}

Transition HdDisplayState::open(svc::SettingId id, PageCall& at) {
    TASTY_SEAT_BODY(HdDisplayState);
    if (!look_field_of(id))
        return access_.open(id, at);
    step(id, CycleDir::Next, at);
    return Transition{};
}

void HdDisplayState::refuse() {
    TASTY_SEAT_BODY(HdDisplayState);
    refusals_.add();
}

void HdDisplayState::set(svc::SettingId id, const svc::SettingEdit& edit, PageCall& at) {
    TASTY_SEAT_BODY(HdDisplayState);
    (void)access_.write(id, edit, at);
}

Transition HdDisplayState::HdMenuOffAction::on_yes(HdDisplayState& s, PageCall& at) {
    TASTY_SEAT_BODY(HdMenuOffAction);
    const svc::SettingValue classic = svc::SettingValue::number(
        svc::SettingNumber::of_enum(app::OsdStyle::Classic)
    );
    (void)s.access_.write(svc::SettingId::OsdStyle, svc::SettingEdit::assign(classic), at);
    at.menu.style.choose_classic();
    return Transition::close_all();
}

std::optional<Transition> HdDisplayPlan::answer(const PopupAnswer& answer, PageCall& at) {
    TASTY_SEAT_BODY(HdDisplayPlan);
    return state_.access_.answer(answer, at);
}

}
