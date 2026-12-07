// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_display_plan.h"

#include <array>

#include "app/audio_pump.h"
#include "app/hd/hd_themes.h"
#include "app/ui_request.h"
#include "app/video_filter_desk.h"
#include "ui/hd_plan_inputs.h"
#include "ui/osd_style_preference.h"
#include "ui/page_ask.h"
#include "ui/page_context.h"
#include "infra/tally.h"

namespace mister::ui {
namespace {

constexpr std::array<std::string_view, 3> kClassicBody{
    "Switch to the classic menu?",
    "Switch back from",
    "System > Use HD OSD.",
};

HdAskRow::Spec style_spec(IHdAction& action, infra::OptRef<ConfirmLaunch> confirm) {
    HdAskRow::Spec
        s{.label = "Menu style", .body = kClassicBody, .action = action, .confirm = confirm};
    (void)s.value.assign("HD");
    return s;
}

}

HdDisplayPlan::HdDisplayPlan(const HdPlanInputs& in)
    : ctx_(in.ctx),
      style_(in.style),
      style_row_(style_spec(classic_, in.ctx.launches.confirm)) {
    TASTY_SEAT_BODY(HdDisplayPlan);
    video_proc_ = video_proc_shown_();
    refs_ = {style_row_, layout_row_, colors_row_, display_row_, opacity_row_, video_proc_gate_};
    if (!in.ctx.launches.confirm)
        refusals_.add();
}

bool HdDisplayPlan::video_proc_shown_() const noexcept {
    return (ctx_.filters && ctx_.filters->available())
        || (ctx_.audio && ctx_.audio->filter_answered());
}

PageId HdDisplayPlan::id() const {
    TASTY_SEAT_BODY(HdDisplayPlan);
    return PageId::HdDisplay;
}

std::string_view HdDisplayPlan::title() const {
    TASTY_SEAT_BODY(HdDisplayPlan);
    return "Display";
}

std::span<const std::reference_wrapper<IRow>> HdDisplayPlan::rows() const {
    TASTY_SEAT_BODY(HdDisplayPlan);
    return refs_;
}

void HdDisplayPlan::refresh(const SystemFacts&, const SessionFacts&) {
    TASTY_SEAT_BODY(HdDisplayPlan);
    video_proc_ = video_proc_shown_();
}

infra::Tally HdDisplayPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdDisplayPlan);
    return refusals_;
}

std::uint32_t HdDisplayPlan::commands_published() const noexcept {
    TASTY_SEAT_BODY(HdDisplayPlan);
    return published_;
}

Transition HdDisplayPlan::ClassicAction::on_yes() {
    TASTY_SEAT_BODY(ClassicAction);
    if (!push_ask(
            plan_.ctx_.ui_requests,
            app::UiRequest::SetOsdStyle{.style = app::OsdStyle::Classic}
        )) {
        plan_.refusals_.add();
    } else {
        ++plan_.published_;
    }
    return Transition::choose_classic_style();
}

app::hd::PageDescription::Row HdDisplayPlan::LookRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(LookRow);
    app::hd::PageDescription::Row r{};
    r.kind = app::hd::PageDescription::RowKind::Value;
    r.steps = true;
    (void)r.label.assign(label_);
    (void)r.value.assign(app::hd::hd_look_choice_name(field_, plan_.style_.look()));
    return r;
}

Transition HdDisplayPlan::LookRow::select(const RowCx& cx) {
    TASTY_SEAT_BODY(LookRow);
    return step(CycleDir::Next, cx);
}

Transition HdDisplayPlan::LookRow::step(CycleDir dir, const RowCx&) {
    TASTY_SEAT_BODY(LookRow);
    const app::HdLook look = plan_.style_.look();
    const std::uint8_t next = app::hd::hd_look_step(field_, look, dir);
    if (next == app::hd_look_get(look, field_))
        return Transition{};
    plan_.style_.choose_look(field_, next);
    if (!push_ask(
            plan_.ctx_.ui_requests,
            app::UiRequest::SetHdLook{.field = field_, .value = next}
        )) {
        plan_.refusals_.add();
    } else {
        ++plan_.published_;
    }
    return Transition{};
}

}
