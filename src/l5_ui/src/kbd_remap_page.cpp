// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/kbd_remap_page.h"

#include <linux/input-event-codes.h>

#include <string>
#include <string_view>

#include "app/input/capture_arm.h"
#include "infra/hex_text.h"
#include "os/clock.h"
#include "ui/controller_port.h"
#include "ui/draw_classic.h"
#include "ui/engine_core.h"
#include "ui/osd_renderer.h"
#include "ui/page_context.h"
#include "ui/page_row.h"
#include "ui/page_walk.h"
#include "ui/ui_event.h"

namespace mister::ui {

namespace {

constexpr svc::EvdevCode kFinishKey{KEY_ENTER};
constexpr svc::EvdevCode kClearKey{KEY_ESC};

constexpr std::string_view kTitle = "Keyboard";
constexpr proto::OsdRow kPromptRow{3};
constexpr proto::OsdRow kLeavingRow{4};
constexpr proto::OsdRow kDeviceRow{5};

struct HelpRow {
    proto::OsdRow row;
    std::string_view text;
};

constexpr HelpRow kHelpBox[] = {
    {proto::OsdRow{8},
     "\x80\x81\x81\x81\x81\x81\x81\x81\x81\x81\x81\x81\x81\x81\x81"
     "\x81\x81\x81\x81\x81\x81\x81\x81\x81\x81\x81\x81\x81\x82"},
    {proto::OsdRow{9}, "\x83                           \x83"},
    {proto::OsdRow{10}, "\x83      Enter \x16 Finish       \x83"},
    {proto::OsdRow{11}, "\x83        ESC \x16 Clear        \x83"},
    {proto::OsdRow{12}, "\x83                           \x83"},
    {proto::OsdRow{13},
     "\x85\x81\x81\x81\x81\x81\x81\x81\x81\x81\x81\x81\x81\x81\x81"
     "\x81\x81\x81\x81\x81\x81\x81\x81\x81\x81\x81\x81\x81\x84"},
};

consteval bool help_box_is_square() {
    constexpr std::size_t kBoxColumns = 29;
    for (const HelpRow& r : kHelpBox)
        if (r.text.size() != kBoxColumns)
            return false;
    return true;
}

static_assert(help_box_is_square(), "every line of the help box is 29 columns");

std::string map_to_line(svc::EvdevCode from) {
    const infra::HexText code = infra::HexText::zero_padded(
        from.key_byte().value_or(0),
        infra::HexCase::Upper
    );
    return std::string{"  Press key to map 0x"} + code.c_str() + " to";
}

std::string keyboard_line(const app::input::CaptureHit& keyboard) {
    return std::string{"    on keyboard "}
    + keyboard.vid.padded_text().c_str()
        + ":"
        + keyboard.pid.padded_text().c_str();
}

}

void KbdRemapPage::on_exit(PageCall& at) noexcept {
    TASTY_SEAT_BODY(KbdRemapPage);
    disarm_(at);
}

PageId KbdRemapPage::id() const {
    TASTY_SEAT_BODY(KbdRemapPage);
    return PageId::KbdMap;
}

PageFacts KbdRemapPage::facts() const {
    TASTY_SEAT_BODY(KbdRemapPage);
    PageFacts f{};
    f.wake_every_round = true;
    f.allows_global_hotkeys = false;
    f.captures_keys = true;
    return f;
}

infra::Tally KbdRemapPage::refusals() const noexcept {
    TASTY_SEAT_BODY(KbdRemapPage);
    return refusals_;
}

void KbdRemapPage::on_enter(PageCall& at) {
    TASTY_SEAT_BODY(KbdRemapPage);
    if (at.ctx.controllers && map_sources(at.ctx).writes)
        return;
    refusals_.add();
    phase_ = Phase::Finishing;
}

void KbdRemapPage::arm_(PageCall& at) {
    token_ = at.ctx.controllers->arm_one(app::input::CaptureMode::OneKey);
    if (token_)
        return;
    refusals_.add();
    phase_ = Phase::Finishing;
}

os::Deadline KbdRemapPage::in_(std::chrono::nanoseconds span, const PageView& at) const {
    return at.ctx.clock ? os::Deadline::in(*at.ctx.clock, span) : os::Deadline::immediate();
}

bool KbdRemapPage::is_repeat_(svc::EvdevCode code, const PageView& at) const {
    return caught_
        && caught_->code == code
        && at.ctx.clock
        && !caught_->repeats_end.expired(*at.ctx.clock);
}

void KbdRemapPage::rearm_(PageCall& at) {
    if (token_ || !caught_ || !at.ctx.clock)
        return;
    if (!caught_->arm_at) {
        caught_->arm_at = in_(kMakeWait, at.view());
    } else if (caught_->arm_at->expired(*at.ctx.clock)) {
        arm_(at);
    }
}

void KbdRemapPage::disarm_(PageCall& at) {
    if (token_ && at.ctx.controllers)
        at.ctx.controllers->disarm();
    token_.reset();
}

void KbdRemapPage::poll_(PageCall& at) {
    if (!token_ || !at.ctx.controllers)
        return;
    const std::optional<app::input::CaptureHit> hit = at.ctx.controllers->hit();
    if (!hit || hit->token != *token_)
        return;

    if (hit->as_joystick)
        return arm_(at);
    token_.reset();
    const bool repeat = is_repeat_(hit->code, at.view());
    caught_.emplace(Caught{.code = hit->code, .repeats_end = in_(kRepeatSpan, at.view())});
    if (repeat)
        return;
    if (phase_ == Phase::Source) {
        take_source_(*hit, at);
    } else {
        take_target_(hit->code);
    }
}

void KbdRemapPage::take_source_(const app::input::CaptureHit& hit, PageCall& at) {
    if (hit.code == kFinishKey)
        return leave_(Ending::Finish, at);
    if (hit.code == kClearKey)
        return leave_(Ending::Clear, at);
    if (!keyboard_) {
        keyboard_ = hit;
        doc_.emplace(KbdRemapDoc::load(hit, map_sources(at.ctx)));
    }
    from_ = hit.code;
    phase_ = Phase::Target;
}

void KbdRemapPage::take_target_(svc::EvdevCode code) {
    if (code == from_)
        return;
    if (doc_->set({.from = from_, .to = code})) {
        dirty_ = true;
    } else {
        refusals_.add();
    }
    phase_ = Phase::Source;
}

void KbdRemapPage::leave_(Ending how, PageCall& at) {
    disarm_(at);
    const bool clear = how == Ending::Clear && keyboard_.has_value();
    if (clear) {
        if (!KbdRemapDoc::forget(*keyboard_, *map_sources(at.ctx).writes))
            refusals_.add();
    } else if (dirty_ && !doc_->save(*map_sources(at.ctx).writes)) {
        refusals_.add();
    }
    phase_ = clear ? Phase::Clearing : Phase::Finishing;
    leave_at_ = in_(kLeaveHold, at.view());
}

Transition KbdRemapPage::on_tick(PageCall& at) {
    TASTY_SEAT_BODY(KbdRemapPage);
    if (leaving()) {
        if (at.ctx.clock && !leave_at_.expired(*at.ctx.clock))
            return Transition{};
        return Transition::pop();
    }
    rearm_(at);
    poll_(at);
    return Transition{};
}

Transition KbdRemapPage::handle(const UiEvent& ev, PageCall& at) {
    TASTY_SEAT_BODY(KbdRemapPage);
    poll_(at);
    if (leaving())
        return Transition{};
    if (!token_) {
        caught_.reset();
        if (ev.raw.is_release())
            arm_(at);
        return Transition{};
    }

    if (ev.buttons.intersects({UiEvent::PadBack | UiEvent::Select})) {
        leave_(Ending::Finish, at);
    } else if (ev.buttons.intersects({UiEvent::Menu})) {
        leave_(Ending::Clear, at);
    }
    return Transition{};
}

bool KbdRemapPage::walk(PageWalk& out, const PageView&) const {
    TASTY_SEAT_BODY(KbdRemapPage);
    (void)out.page.title.assign(kTitle);
    out.title_arrow = OsdRenderer::kArrowNone;

    std::string prompt;
    std::string leaving_line;
    std::string device;
    switch (phase_) {
        case Phase::Source:
            prompt = "     Press key to change";
            if (keyboard_)
                device = keyboard_line(*keyboard_);
            break;
        case Phase::Target:
            prompt = map_to_line(from_);
            device = "      on any keyboard";
            break;
        case Phase::Finishing:
            leaving_line = "          Finishing";
            break;
        case Phase::Clearing:
            leaving_line = "          Clearing";
            break;
    }
    const auto text_of = [&](proto::OsdRow row) -> std::string_view {
        if (row == kPromptRow)
            return prompt;
        if (row == kLeavingRow)
            return leaving_line;
        if (row == kDeviceRow)
            return device;
        if (row == last_osd_row(kFullOsdRows))
            return phase_ == Phase::Target ? std::string_view{} : "           finish";
        for (const HelpRow& r : kHelpBox)
            if (r.row == row)
                return r.text;
        return {};
    };
    for (const RowIndex index : rows(kFullOsdRows)) {
        const proto::OsdRow row = osd_row_at(index.before());
        const std::string_view text = text_of(row);
        PageRow r;
        r.classic = classic_row(
            row,
            text,
            {.inverted = row == last_osd_row(kFullOsdRows) && !text.empty(),
             .arrow = OsdRenderer::kArrowNone}
        );
        if (!out.push(r))
            break;
    }
    return true;
}

}
