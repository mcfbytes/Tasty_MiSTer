// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_input_tester_page.h"

#include <linux/input-event-codes.h>

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

#include "app/hd/page_description.h"
#include "app/input/device_roster.h"
#include "os/clock.h"
#include "ui/controller_port.h"
#include "ui/draw_classic.h"
#include "ui/device_faces.h"
#include "ui/input_code_names.h"
#include "ui/page_context.h"
#include "ui/page_walk.h"
#include "ui/ui_event.h"

namespace mister::ui {

namespace {

using app::input::AxisLevel;
using app::input::CaptureFrame;

constexpr svc::EvdevCode kModeButton{BTN_MODE};
constexpr svc::EvdevCode kSelectButton{BTN_SELECT};
constexpr svc::EvdevCode kStartButton{BTN_START};

constexpr svc::EvdevCode kStickX{ABS_X};
constexpr svc::EvdevCode kStickY{ABS_Y};

constexpr std::string_view kFooter = "Hold Menu: Back";

constexpr std::array<proto::OsdRow, 3> kLineRows{
    proto::OsdRow{3},
    proto::OsdRow{5},
    proto::OsdRow{7}
};

bool same(const CaptureFrame& a, const CaptureFrame& b) noexcept {
    return a.presses == b.presses && a.held == b.held && a.axes == b.axes && a.state == b.state;
}

}

HdInputTesterPage::HdInputTesterPage(Spec spec) : spec_(std::move(spec)) {}

void HdInputTesterPage::on_exit(PageCall& at) noexcept {
    TASTY_SEAT_BODY(HdInputTesterPage);
    if (token_ && at.ctx.controllers)
        at.ctx.controllers->disarm();
}

PageId HdInputTesterPage::id() const {
    TASTY_SEAT_BODY(HdInputTesterPage);
    return PageId::HdInputTester;
}

void HdInputTesterPage::on_enter(PageCall& at) {
    TASTY_SEAT_BODY(HdInputTesterPage);
    if (!at.ctx.controllers) {
        refusals_.add();
        return;
    }
    token_ = at.ctx.controllers->stream(spec_.device);
    if (!token_)
        refusals_.add();
}

const CaptureFrame* HdInputTesterPage::live_frame_(const PageView& at) const noexcept {
    if (!at.ctx.controllers || !token_)
        return nullptr;
    const std::optional<CaptureFrame>& f = at.ctx.controllers->frame();
    if (!f || f->token != *token_)
        return nullptr;
    return &*f;
}

Transition HdInputTesterPage::leave_(PageCall& at) {
    if (token_ && at.ctx.controllers)
        at.ctx.controllers->disarm();
    token_.reset();
    done_ = true;
    return Transition::pop();
}

Transition HdInputTesterPage::on_tick(PageCall& at) {
    TASTY_SEAT_BODY(HdInputTesterPage);
    if (done_)
        return Transition::pop();
    const app::input::DeviceRoster* roster = at.ctx.controllers ? at.ctx.controllers->roster()
                                                                : nullptr;
    if (roster != nullptr) {
        if (const auto entry = roster->find(spec_.device))
            device_ = device_name_shown(at.ctx, *entry);
    }
    if (!at.ctx.clock)
        return Transition{};
    const os::RawMonotonicClock::time_point now = at.ctx.clock->now();
    const CaptureFrame* frame = live_frame_(at.view());
    if (!last_move_)
        last_move_ = now;
    if (frame != nullptr && (!seen_ || !same(*seen_, *frame))) {
        seen_ = *frame;
        last_move_ = now;
    }
    if (now - *last_move_ >= kIdle)
        return leave_(at);
    if (frame == nullptr)
        return Transition{};
    const bool menu = frame->holds(kModeButton)
        || (frame->holds(kSelectButton) && frame->holds(kStartButton));
    if (!menu) {
        menu_down_.reset();
        return Transition{};
    }
    if (!menu_down_)
        menu_down_ = now;
    if (now - *menu_down_ >= kLeaveHold)
        return leave_(at);
    return Transition{};
}

Transition HdInputTesterPage::handle(const UiEvent& ev, PageCall& at) {
    TASTY_SEAT_BODY(HdInputTesterPage);
    if (ev.buttons.intersects({UiEvent::Menu | UiEvent::Back}))
        return leave_(at);
    return Transition{};
}

PageFacts HdInputTesterPage::facts() const {
    TASTY_SEAT_BODY(HdInputTesterPage);
    PageFacts f{};

    f.wake_every_round = !done_;
    f.allows_global_hotkeys = false;
    return f;
}

infra::Tally HdInputTesterPage::refusals() const noexcept {
    TASTY_SEAT_BODY(HdInputTesterPage);
    return refusals_;
}

AxisLevel HdInputTesterPage::ring_of(svc::Deadzone deadzone) noexcept {
    return AxisLevel::of_deadzone(deadzone);
}

app::hd::CanvasModel HdInputTesterPage::canvas_of(const CaptureFrame& frame, AxisLevel ring) {
    app::hd::CanvasModel c{};
    c.kind = app::hd::CanvasModel::Kind::Tester;
    if (frame.state == app::input::FrameState::Lost) {
        (void)c.prompt.assign("Controller disconnected");
        return c;
    }
    for (const svc::EvdevCode h : frame.held) {
        if (h.is_unset())
            break;
        const app::hd::PadPart part = input_code_part(h);
        if (part != app::hd::PadPart::None)
            c.held = c.held.with(part);
    }
    std::optional<AxisLevel> x{};
    std::optional<AxisLevel> y{};
    const auto listed = frame.listed_axes();
    for (std::size_t i = 0; i < listed.size() && i < c.bars.size(); ++i) {
        const app::input::FrameAxis& a = *listed[i];
        (void)c.bars[i].name.assign(input_axis_label(a.code).view());
        c.bars[i].level = a.level;
        if (a.code == kStickX)
            x = a.level;
        if (a.code == kStickY)
            y = a.level;
    }
    if (x && y)
        c.plot = app::hd::StickPlot{.x = *x, .y = *y, .ring = ring, .shown = true};
    (void)c.prompt.assign("Hold Menu to leave");
    return c;
}

app::hd::CanvasModel HdInputTesterPage::canvas(const PageView& at) const {
    const CaptureFrame* frame = live_frame_(at);
    app::hd::CanvasModel c{};
    if (frame != nullptr) {
        c = canvas_of(*frame, ring_of(spec_.deadzone));
    } else {
        c.kind = app::hd::CanvasModel::Kind::Tester;
        (void)c.prompt.assign(token_ ? "Press a button on the controller" : "Not available");
    }
    (void)c.device.assign(device_);
    return c;
}

bool HdInputTesterPage::describe(app::hd::PageDescription& out, const PageView& at) const {
    TASTY_SEAT_BODY(HdInputTesterPage);
    app::hd::PageDescription desc{};
    (void)desc.title.assign("Test controller");
    desc.shape = app::hd::PageDescription::Shape::Canvas;
    desc.confirm = out.confirm;
    desc.canvas = canvas(at);
    (void)desc.footer.assign(kFooter);
    (void)desc.help.assign("Press buttons and move the sticks; the ring is the dead zone.");
    out = desc;
    return true;
}

bool HdInputTesterPage::walk(PageWalk& out, const PageView& at) const {
    TASTY_SEAT_BODY(HdInputTesterPage);
    (void)out.page.title.assign("Test controller");
    out.title_arrow = OsdRenderer::kArrowNone;
    const app::hd::CanvasModel c = canvas(at);
    std::string held;
    if (const CaptureFrame* frame = live_frame_(at)) {
        for (const svc::EvdevCode h : frame->held) {
            if (h.is_unset())
                break;
            if (!held.empty())
                held += ", ";
            held += input_code_label(h).view();
        }
    }
    const std::array<std::string_view, kLineRows.size()> lines{
        c.prompt.view(),
        std::string_view{held},
        kFooter
    };
    RowCount total{};
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (lines[i].empty())
            continue;
        PageRow r;
        r.has_hd = true;
        r.hd.kind = app::hd::PageDescription::RowKind::Text;
        (void)r.hd.label.assign(lines[i]);
        r.classic = classic_row(kLineRows[i], lines[i], {.arrow = OsdRenderer::kArrowNone});
        if (!out.push(r))
            break;
        total += kOneRow;
    }
    out.page.first = RowIndex{};
    out.page.total = total;
    return true;
}

}
