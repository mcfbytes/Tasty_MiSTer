// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/button_remap_page.h"

#include <linux/input-event-codes.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "ui/controller_port.h"
#include "ui/draw_classic.h"
#include "ui/osd_renderer.h"
#include "ui/page_arg.h"
#include "ui/page_context.h"
#include "ui/page_row.h"
#include "ui/page_walk.h"
#include "ui/rule_texts.h"
#include "ui/ui_event.h"

namespace mister::ui {

namespace {

using app::input::ChordHold;

constexpr std::string_view kTitle = "Button/Key remap";

constexpr svc::EvdevCode kFinishKey{KEY_ENTER};
constexpr svc::EvdevCode kUserTapKey{KEY_ALTERASE};
constexpr svc::EvdevCode kListKey{KEY_F12};
constexpr svc::EvdevCode kClearKey{KEY_ESC};

constexpr std::size_t kFinishPresses = 2;

constexpr proto::OsdRow kBoxFirst{5};

constexpr proto::OsdRow kResetFirst{3};
constexpr proto::OsdRow kResetRow{4};
constexpr proto::OsdRow kResetLast{5};
constexpr std::string_view kBoxLines[] = {
    "Supported mapping:",
    "",
    " Button(s)/Key(s) -> Key(s)",
    "Button(s) -> Button(s)",
    "",
    "     OK-hold \x16 Advanced  ",
    "     Menu \x16 Finish ",
    "Menu-hold \x16 Clear  "
};

std::string box_text(proto::OsdRow row) {
    const RowIndex at = row_index_of(row);
    const RowIndex first = row_index_of(kBoxFirst);
    const RowSpan<const std::string_view> lines{kBoxLines};
    if (at == first)
        return info_box_top();
    if (at == first.next() + lines.size())
        return info_box_bottom();
    if (at < first)
        return {};
    const infra::OptRef<const std::string_view> line = lines.find(row_after(at - first.next()));
    return line ? info_box_line(*line) : std::string{};
}

}

ButtonRemapPage::ButtonRemapPage(Spec spec) : spec_(std::move(spec)), run_(spec_.port) {}

PageId ButtonRemapPage::id() const {
    TASTY_SEAT_BODY(ButtonRemapPage);
    return PageId::ButtonRemap;
}

PageFacts ButtonRemapPage::facts() const {
    TASTY_SEAT_BODY(ButtonRemapPage);
    PageFacts f{};
    f.wake_every_round = true;
    f.allows_global_hotkeys = false;
    return f;
}

infra::Tally ButtonRemapPage::refusals() const noexcept {
    TASTY_SEAT_BODY(ButtonRemapPage);
    return refusals_;
}

void ButtonRemapPage::on_enter(PageContext& ctx) {
    TASTY_SEAT_BODY(ButtonRemapPage);
    clock_ = ctx.clock;
    if (!spec_.maps.writes) {
        refusals_.add();
        phase_ = Phase::Finishing;
        return;
    }
    arm_();
}

void ButtonRemapPage::arm_() {
    if (run_.arm())
        return;
    refusals_.add();
    phase_ = Phase::Finishing;
}

void ButtonRemapPage::name_device_(svc::KeyHash device) {
    if (entry_ || !device.is_bound() || !spec_.port)
        return;
    const app::input::DeviceRoster* roster = spec_.port->roster();
    if (roster == nullptr)
        return;
    const infra::OptRef<const app::input::RosterEntry> e = roster->find(device);
    if (!e)
        return;
    entry_ = *e;
    numbering_ = svc::input::DeviceIndexMaps::of(e->key_bits, e->abs_bits);
    doc_.emplace(AdvancedDoc::load(*e, spec_.core, spec_.maps));
}

Transition ButtonRemapPage::on_tick(PageContext& ctx) {
    TASTY_SEAT_BODY(ButtonRemapPage);
    if (leaving()) {
        if (clock_ && !leave_at_.expired(*clock_))
            return Transition{};
        return menu_owed_ ? Transition::close_all() : Transition::pop();
    }

    if (reset_ != Reset::None)
        return reset_ == Reset::Done ? Transition::pop() : Transition{};
    const os::RawMonotonicClock::time_point now = ctx.clock ? ctx.clock->now()
                                                            : os::RawMonotonicClock::time_point{};
    run_.poll(now);
    name_device_(run_.device());
    if (phase_ == Phase::Source)
        return source_(now);
    target_();
    return Transition{};
}

Transition ButtonRemapPage::source_(os::RawMonotonicClock::time_point now) {

    if (run_.is_only(kListKey))
        return run_.side().closed ? Transition::pop() : open_list_();
    const std::span<const svc::EvdevCode> pressed = run_.side().pressed();
    for (const svc::EvdevCode key : pressed.first(std::min(pressed.size(), kFinishPresses))) {
        if (key != kFinishKey && key != kUserTapKey)
            continue;
        leave_(Ending::Finish);
        return Transition{};
    }
    const ChordHold held = run_.held_long(now);
    if (held == ChordHold::Ok)
        return open_list_();
    if (held == ChordHold::Menu) {
        leave_(Ending::Clear);
        return Transition{};
    }
    if (!run_.side().closed)
        return Transition{};
    if (run_.is_only(kClearKey)) {
        leave_(Ending::Clear);
    } else if (run_.side().hold == ChordHold::Menu) {
        leave_(Ending::Finish);
    } else {
        from_ = run_.side().codes;
        phase_ = Phase::Target;
        arm_();
    }
    return Transition{};
}

void ButtonRemapPage::target_() {
    if (!run_.side().closed)
        return;
    const svc::input::AdvancedRule rule{.outputs = run_.side().codes, .inputs = from_};
    if (!doc_ || (doc_->store(std::nullopt, rule) && !doc_->save(*spec_.maps.writes)))
        refusals_.add();
    phase_ = Phase::Source;
    arm_();
}

Transition ButtonRemapPage::open_list_() {
    if (!entry_) {
        refusals_.add();
        leave_(Ending::Finish);
        return Transition{};
    }
    run_.disarm();
    return Transition::replace(PageId::AdvancedMapList, PageArg{entry_->key});
}

void ButtonRemapPage::leave_(Ending how) {
    run_.disarm();
    const bool clear = how == Ending::Clear;
    if (clear)
        forget_();
    phase_ = clear ? Phase::Clearing : Phase::Finishing;
    leave_at_ = clock_ ? os::Deadline::in(*clock_, kLeaveHold) : os::Deadline::immediate();
}

void ButtonRemapPage::forget_() {
    if (!entry_ || !AdvancedDoc::forget(*entry_, spec_.core, *spec_.maps.writes))
        refusals_.add();
}

bool ButtonRemapPage::take_user_hold(UserHold hold) {
    TASTY_SEAT_BODY(ButtonRemapPage);
    if (hold == UserHold::Began) {
        if (leaving() || reset_ != Reset::None)
            return false;
        name_device_(run_.device().is_bound() ? run_.device() : run_.touched());
        if (!entry_)
            return false;
        reset_ = Reset::Held;
        return true;
    }
    if (reset_ != Reset::Held)
        return false;
    run_.disarm();
    forget_();
    reset_ = Reset::Done;
    return true;
}

Transition ButtonRemapPage::handle(const UiEvent& ev) {
    TASTY_SEAT_BODY(ButtonRemapPage);
    if (leaving())
        menu_owed_ = menu_owed_ || ev.buttons.intersects({UiEvent::Menu});
    if (phase_ == Phase::Source
        && reset_ == Reset::None
        && !ev.raw.is_release()
        && svc::EvdevCode::of(ev.raw) == kUserTapKey)
        leave_(Ending::Finish);
    return Transition{};
}

bool ButtonRemapPage::walk(PageWalk& out) const {
    TASTY_SEAT_BODY(ButtonRemapPage);
    (void)out.page.title.assign(kTitle);
    out.title_arrow = OsdRenderer::kArrowNone;

    const std::string pressed = centred_codes_text(run_.side().pressed(), numbering_);
    std::array<std::string, 4> prompt;
    switch (phase_) {
        case Phase::Source:
            prompt = {"       Press button(s) ", "     or key(s) to change", pressed};
            break;
        case Phase::Target:
            if (from_.front().is_key()) {
                prompt = {"     Press key(s) to map to", "        on a keyboard", pressed};
            } else {
                prompt = {
                    "   Press button(s) to map to",
                    "        on the same pad",
                    "    or key(s) on a keyboard",
                    pressed
                };
            }
            break;
        case Phase::Finishing:
            prompt[1] = "          Finishing";
            break;
        case Phase::Clearing:
            prompt[1] = "          Clearing";
            break;
    }
    const RowSpan<const std::string> prompts{prompt};
    for (const RowIndex at : rows(kFullOsdRows)) {
        const proto::OsdRow row = osd_row_at(at.before());
        const bool last = row == last_osd_row(kFullOsdRows);
        std::string text = box_text(row);

        if (at != RowIndex{} && at.before() <= prompts.size())
            text = prompts[row_after(at.before() - kOneRow)];
        if (last && !leaving())
            text = " Esc \x16 Clear, Enter \x16 Finish";

        if (reset_ != Reset::None && row >= kResetFirst && row <= kResetLast)
            text = row == kResetRow ? kUserHoldResetText : std::string_view{};
        PageRow r;
        r.classic = classic_row(
            row,
            text,
            {.inverted = last && !text.empty(), .arrow = OsdRenderer::kArrowNone}
        );
        if (!out.push(r))
            break;
    }
    return true;
}

}
