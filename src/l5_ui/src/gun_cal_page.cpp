// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/gun_cal_page.h"

#include <linux/input-event-codes.h>

#include <string>
#include <string_view>
#include <utility>

#include "app/input/capture_frame.h"
#include "app/input/device_roster.h"
#include "app/recents/ui_write_lane.h"
#include "os/clock.h"
#include "ui/controller_port.h"
#include "ui/draw_classic.h"
#include "ui/key_decoder.h"
#include "ui/osd_renderer.h"
#include "ui/page_context.h"
#include "ui/page_row.h"
#include "ui/page_walk.h"
#include "ui/ui_event.h"

namespace mister::ui {

namespace {

constexpr std::string_view kTitle = "Lightgun Calibration";
constexpr proto::OsdRow kTopRow{0};
constexpr proto::OsdRow kSidesRow{7};
constexpr proto::OsdRow kPromptRow{9};
constexpr proto::OsdRow kPressRow{10};
constexpr proto::OsdRow kConfirmRow{11};
constexpr proto::OsdRow kBottomRow{13};

constexpr std::string_view kCentred = "           ";
constexpr std::string_view kBetween = "                 ";

constexpr char kLeftMark = 0x11;
constexpr char kRightMark = 0x10;

std::string_view prompt_of(proto::OsdRow row) noexcept {
    if (row == kPromptRow)
        return "     Point to the edge of";
    if (row == kPressRow)
        return "   screen and press trigger";
    if (row == kConfirmRow)
        return "         to confirm";
    if (row == last_osd_row(kFullOsdRows))
        return "           Cancel";
    return {};
}

}

GunCalPage::GunCalPage(Spec spec) : spec_(std::move(spec)) {}

void GunCalPage::on_exit(PageCall& at) noexcept {
    TASTY_SEAT_BODY(GunCalPage);
    release_guns_(at);
}

PageId GunCalPage::id() const {
    TASTY_SEAT_BODY(GunCalPage);
    return PageId::LightGunCal;
}

PageFacts GunCalPage::facts() const {
    TASTY_SEAT_BODY(GunCalPage);
    PageFacts f{};
    f.wake_every_round = true;
    f.allows_global_hotkeys = false;
    return f;
}

infra::Tally GunCalPage::refusals() const noexcept {
    TASTY_SEAT_BODY(GunCalPage);
    return refusals_;
}

void GunCalPage::on_enter(PageCall& at) {
    TASTY_SEAT_BODY(GunCalPage);
    if (at.ctx.controllers && at.ctx.writes)
        token_ = at.ctx.controllers->stream_guns();
    if (!token_)
        refusals_.add();
    if (at.ctx.clock)
        blink_at_ = os::Deadline::in(*at.ctx.clock, kBlink);
}

Transition GunCalPage::on_tick(PageCall& at) {
    TASTY_SEAT_BODY(GunCalPage);
    if (!token_)
        return Transition::pop();
    if (at.ctx.clock && blink_at_.expired(*at.ctx.clock)) {
        blink_at_ = os::Deadline::in(*at.ctx.clock, kBlink);
        lit_ = !lit_;
    }
    const std::optional<app::input::CaptureFrame>& frame = at.ctx.controllers->frame();
    if (!frame || frame->token != *token_)
        return Transition{};
    return take_(*frame, at) ? Transition::close_all() : Transition{};
}

bool GunCalPage::take_(const app::input::CaptureFrame& frame, PageCall& at) {
    if (!frame.aim) {
        pulling_.reset();
        return false;
    }
    aim_ = *frame.aim;
    if (aim_.trigger) {
        const bool pressed = !pulling_ && frame.presses != infra::Tally{};
        pulling_ = frame.device;

        if (pressed)
            press_();
        return false;
    }
    if (pulling_ != frame.device)
        return false;
    pulling_.reset();
    return asked_ == Edge::kCount && save_(frame.device, at);
}

void GunCalPage::press_() {
    switch (asked_) {
        case Edge::Top:
            taken_[infra::ordinal(asked_)] = aim_.y;
            asked_ = Edge::Bottom;
            return;
        case Edge::Bottom:
            taken_[infra::ordinal(asked_)] = aim_.y;
            asked_ = Edge::Left;
            return;
        case Edge::Left:
            taken_[infra::ordinal(asked_)] = aim_.x;
            asked_ = Edge::Right;
            return;
        case Edge::Right:
            taken_[infra::ordinal(asked_)] = aim_.x;
            asked_ = Edge::kCount;
            return;
        case Edge::kCount:
            return;
    }
}

bool GunCalPage::save_(svc::KeyHash gun, PageCall& at) {
    const auto taken = [this](Edge e) {
        return taken_[infra::ordinal(e)];
    };
    const app::input::DeviceRoster* roster = at.ctx.controllers->roster();
    const infra::OptRef<const app::input::RosterEntry> entry = roster
        ? roster->find(gun)
        : infra::OptRef<const app::input::RosterEntry>{};
    if (entry) {
        const std::optional<GunCalDoc> doc = GunCalDoc::of_corners(
            *entry,
            spec_.core,
            {.top_left = {.x = taken(Edge::Left), .y = taken(Edge::Top)},
             .bottom_right = {.x = taken(Edge::Right), .y = taken(Edge::Bottom)}}
        );
        if (doc && doc->save(*at.ctx.writes))
            return true;
    }
    refusals_.add();
    start_over_();
    return false;
}

void GunCalPage::start_over_() noexcept {
    asked_ = Edge::Top;
    taken_ = Edges{};
}

void GunCalPage::release_guns_(PageCall& at) noexcept {
    if (token_ && at.ctx.controllers)
        at.ctx.controllers->disarm();
    token_.reset();
}

Transition GunCalPage::handle(const UiEvent& ev, PageCall& at) {
    TASTY_SEAT_BODY(GunCalPage);
    if (KeyDecoder::is_make(ev.raw, svc::EvdevCode{KEY_F10})) {

        if (at.ctx.controllers && at.ctx.controllers->has_light_gun())
            start_over_();
        return Transition{};
    }
    if (KeyDecoder::is_make(ev.raw, svc::EvdevCode{KEY_F7})) {
        release_guns_(at);
        return Transition::replace(PageId::JoyMap);
    }
    if (ev.buttons.intersects({UiEvent::Menu | UiEvent::Select}))
        return Transition::close_all();
    if (spec_.opener != MenuMask{} && ev.buttons.intersects({UiEvent::Up | UiEvent::Down}))
        return Transition::pop();
    return Transition{};
}

svc::input::AbsValue GunCalPage::shown_(Edge edge) const noexcept {
    if (edge != asked_)
        return taken_[infra::ordinal(edge)];
    return edge == Edge::Top || edge == Edge::Bottom ? aim_.y : aim_.x;
}

std::string GunCalPage::field_(Edge edge) const {
    const bool marked = lit_ && edge == asked_;
    std::string out(1, marked ? kLeftMark : ' ');
    out += shown_(edge).reading().view();
    out += marked ? kRightMark : ' ';
    return out;
}

bool GunCalPage::walk(PageWalk& out, const PageView&) const {
    TASTY_SEAT_BODY(GunCalPage);
    (void)out.page.title.assign(kTitle);
    out.title_arrow = OsdRenderer::kArrowNone;
    for (const RowIndex index : rows(kFullOsdRows)) {
        const proto::OsdRow row = osd_row_at(index.before());
        std::string text{prompt_of(row)};
        if (row == kTopRow)
            text = std::string{kCentred} + field_(Edge::Top);
        if (row == kSidesRow)
            text = field_(Edge::Left).append(kBetween) + field_(Edge::Right);
        if (row == kBottomRow)
            text = std::string{kCentred} + field_(Edge::Bottom);
        PageRow r;
        r.classic = classic_row(
            row,
            text,
            {.inverted = row == last_osd_row(kFullOsdRows), .arrow = OsdRenderer::kArrowNone}
        );
        if (!out.push(r))
            break;
    }
    return true;
}

}
