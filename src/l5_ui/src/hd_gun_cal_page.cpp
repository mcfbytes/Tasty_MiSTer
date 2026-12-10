// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_gun_cal_page.h"

#include <linux/input-event-codes.h>

#include <string_view>
#include <utility>

#include "app/hd/canvas_model.h"
#include "app/input/axis_level.h"
#include "app/input/capture_frame.h"
#include "app/recents/ui_write_lane.h"
#include "os/clock.h"
#include "ui/controller_port.h"
#include "ui/engine_map_docs.h"
#include "ui/hd_devices_plan.h"
#include "ui/key_decoder.h"
#include "ui/page_context.h"
#include "ui/ui_event.h"

namespace mister::ui {

namespace {

constexpr svc::EvdevCode kResetKey{KEY_DELETE};
constexpr std::string_view kTitle = "Light gun calibration";
constexpr std::string_view kFooter = "Trigger: Set corner   Delete: Reset   Back: Leave";
constexpr app::hd::StepNumber kCorners{2};
}

void HdGunCalPage::widen_(svc::input::GunPoint aim) noexcept {
    seen_ = seen_ ? seen_->widened(aim) : svc::input::GunCal::of(aim);
}

HdGunCalPage::HdGunCalPage(Spec spec) : spec_(std::move(spec)) {}

HdGunCalPage::~HdGunCalPage() {
    if (token_ && spec_.port)
        spec_.port->disarm();
}

PageId HdGunCalPage::id() const {
    TASTY_SEAT_BODY(HdGunCalPage);
    return PageId::LightGunCal;
}

void HdGunCalPage::on_enter(PageContext& ctx) {
    TASTY_SEAT_BODY(HdGunCalPage);
    const app::input::DeviceRoster* roster = spec_.port ? spec_.port->roster() : nullptr;
    const infra::OptRef<const app::input::RosterEntry> e = roster
        ? roster->find(spec_.device)
        : infra::OptRef<const app::input::RosterEntry>{};
    if (!e || e->kind != app::input::DeviceKind::LightGun || !spec_.writes || !ctx.clock) {
        refuse_();
        phase_ = Phase::Done;
        return;
    }
    entry_ = *e;
    device_ = device_name_shown(ctx, *e);
    token_ = spec_.port->stream(spec_.device);
    if (!token_) {
        refuse_();
        phase_ = Phase::Done;
    }
}

void HdGunCalPage::corner_(svc::input::GunPoint aim, os::RawMonotonicClock::time_point now) {
    if (phase_ == Phase::TopLeft) {
        top_left_ = aim;
        phase_ = Phase::BottomRight;
        return;
    }
    const std::optional<GunCalDoc> doc = entry_ && top_left_
        ? GunCalDoc::of_corners(*entry_, spec_.core, {.top_left = *top_left_, .bottom_right = aim})
        : std::nullopt;
    if (!doc || !spec_.writes || !doc->save(*spec_.writes)) {
        refuse_();
        last_ = "Those corners do not span the screen; try again";
        phase_ = Phase::TopLeft;
        return;
    }
    last_ = "Calibration saved";
    phase_ = Phase::Saved;
    saved_at_ = now;
}

Transition HdGunCalPage::on_tick(PageContext& ctx) {
    TASTY_SEAT_BODY(HdGunCalPage);
    if (phase_ == Phase::Done)
        return Transition::pop();
    if (!ctx.clock || !spec_.port)
        return Transition{};
    const os::RawMonotonicClock::time_point now = ctx.clock->now();
    if (phase_ == Phase::Saved) {
        if (saved_at_ && now - *saved_at_ >= kSavedShown)
            return leave_();
        return Transition{};
    }
    const std::optional<app::input::CaptureFrame>& frame = spec_.port->frame();
    if (!frame || !token_ || frame->token != *token_ || !frame->aim)
        return Transition{};
    aim_ = frame->aim;
    widen_(*aim_);
    if (aim_->trigger && !was_down_)
        corner_(*aim_, now);
    was_down_ = aim_->trigger;
    return Transition{};
}

Transition HdGunCalPage::leave_() {
    if (token_ && spec_.port)
        spec_.port->disarm();
    token_.reset();
    phase_ = Phase::Done;
    return Transition::pop();
}

Transition HdGunCalPage::reset_() {
    if (!entry_ || !spec_.writes || !GunCalDoc::forget(*entry_, spec_.core, *spec_.writes)) {
        refuse_();
        return Transition{};
    }
    top_left_.reset();
    phase_ = Phase::TopLeft;
    last_ = "Calibration reset to the gun's defaults";
    return Transition{};
}

Transition HdGunCalPage::handle(const UiEvent& ev) {
    TASTY_SEAT_BODY(HdGunCalPage);
    if (phase_ == Phase::Done)
        return Transition::pop();
    if (KeyDecoder::is_make(ev.raw, kResetKey))
        return reset_();
    if (ev.buttons.intersects({UiEvent::Menu | UiEvent::Back}))
        return leave_();
    return Transition{};
}

HdPromptPage::Face HdGunCalPage::face() const {
    TASTY_SEAT_BODY(HdGunCalPage);
    Face f{};
    f.title = kTitle;
    f.footer = kFooter;
    f.canvas.kind = app::hd::CanvasModel::Kind::Tester;
    (void)f.canvas.device.assign(device_);
    switch (phase_) {
        case Phase::TopLeft:
            f.prompt = entry_ ? "Aim at the top-left corner and pull the trigger" : "Not available";
            f.canvas.step = app::hd::StepCount{.at = app::hd::StepNumber{1}, .of = kCorners};
            break;
        case Phase::BottomRight:
            f.prompt = "Aim at the bottom-right corner and pull the trigger";
            f.canvas.step = app::hd::StepCount{.at = kCorners, .of = kCorners};
            break;
        case Phase::Saved:
            f.prompt = "Saved";
            break;
        case Phase::Done:
            break;
    }
    if (aim_) {
        using app::input::AxisLevel;
        const svc::input::GunCal seen = seen_.value_or(svc::input::GunCal{});
        f.canvas.plot = app::hd::StickPlot{
            .x = AxisLevel::of(aim_->x, seen.x),
            .y = AxisLevel::of(aim_->y, seen.y),
            .ring = {},
            .shown = true
        };
    }
    f.help = last_.empty() ? "The cross shows where the gun points; the corners give its range."
                           : last_;
    return f;
}

}
