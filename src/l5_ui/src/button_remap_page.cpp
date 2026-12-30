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
#include "ui/engine_core.h"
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

ButtonRemapPage::ButtonRemapPage(Spec spec) : spec_(std::move(spec)) {}

void ButtonRemapPage::on_exit(PageCall& at) noexcept {
    TASTY_SEAT_BODY(ButtonRemapPage);
    run_.disarm(at);
}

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

void ButtonRemapPage::on_enter(PageCall& at) {
    TASTY_SEAT_BODY(ButtonRemapPage);
    if (!map_sources(at.ctx).writes) {
        refusals_.add();
        phase_ = Phase::Finishing;
        return;
    }
    arm_(at);
}

void ButtonRemapPage::arm_(PageCall& at) {
    if (run_.arm(at))
        return;
    refusals_.add();
    phase_ = Phase::Finishing;
}

void ButtonRemapPage::name_device_(svc::KeyHash device, PageCall& at) {
    if (entry_ || !device.is_bound() || !at.ctx.controllers)
        return;
    const app::input::DeviceRoster* roster = at.ctx.controllers->roster();
    if (roster == nullptr)
        return;
    const infra::OptRef<const app::input::RosterEntry> e = roster->find(device);
    if (!e)
        return;
    entry_ = *e;
    numbering_ = svc::input::DeviceIndexMaps::of(e->key_bits, e->abs_bits);
    doc_.emplace(AdvancedDoc::load(*e, spec_.core, map_sources(at.ctx)));
}

Transition ButtonRemapPage::on_tick(PageCall& at) {
    TASTY_SEAT_BODY(ButtonRemapPage);
    if (leaving()) {
        if (at.ctx.clock && !leave_at_.expired(*at.ctx.clock))
            return Transition{};
        return menu_owed_ ? Transition::close_all() : Transition::pop();
    }

    if (reset_ != Reset::None)
        return reset_ == Reset::Done ? Transition::pop() : Transition{};
    const os::RawMonotonicClock::time_point now = at.ctx.clock
        ? at.ctx.clock->now()
        : os::RawMonotonicClock::time_point{};
    run_.poll(now, at);
    name_device_(run_.device(), at);
    if (phase_ == Phase::Source)
        return source_(now, at);
    target_(at);
    return Transition{};
}

Transition ButtonRemapPage::source_(os::RawMonotonicClock::time_point now, PageCall& at) {

    if (run_.is_only(kListKey))
        return run_.side().closed ? Transition::pop() : open_list_(at);
    const std::span<const svc::EvdevCode> pressed = run_.side().pressed();
    for (const svc::EvdevCode key : pressed.first(std::min(pressed.size(), kFinishPresses))) {
        if (key != kFinishKey && key != kUserTapKey)
            continue;
        leave_(Ending::Finish, at);
        return Transition{};
    }
    const ChordHold held = run_.held_long(now);
    if (held == ChordHold::Ok)
        return open_list_(at);
    if (held == ChordHold::Menu) {
        leave_(Ending::Clear, at);
        return Transition{};
    }
    if (!run_.side().closed)
        return Transition{};
    if (run_.is_only(kClearKey)) {
        leave_(Ending::Clear, at);
    } else if (run_.side().hold == ChordHold::Menu) {
        leave_(Ending::Finish, at);
    } else {
        from_ = run_.side().codes;
        phase_ = Phase::Target;
        arm_(at);
    }
    return Transition{};
}

void ButtonRemapPage::target_(PageCall& at) {
    if (!run_.side().closed)
        return;
    const svc::input::AdvancedRule rule{.outputs = run_.side().codes, .inputs = from_};
    if (!doc_ || (doc_->store(std::nullopt, rule) && !doc_->save(*map_sources(at.ctx).writes)))
        refusals_.add();
    phase_ = Phase::Source;
    arm_(at);
}

Transition ButtonRemapPage::open_list_(PageCall& at) {
    if (!entry_) {
        refusals_.add();
        leave_(Ending::Finish, at);
        return Transition{};
    }
    run_.disarm(at);
    return Transition::replace(PageId::AdvancedMapList, PageArg{entry_->key});
}

void ButtonRemapPage::leave_(Ending how, PageCall& at) {
    run_.disarm(at);
    const bool clear = how == Ending::Clear;
    if (clear)
        forget_(at);
    phase_ = clear ? Phase::Clearing : Phase::Finishing;
    leave_at_ = at.ctx.clock ? os::Deadline::in(*at.ctx.clock, kLeaveHold)
                             : os::Deadline::immediate();
}

void ButtonRemapPage::forget_(PageCall& at) {
    if (!entry_ || !AdvancedDoc::forget(*entry_, spec_.core, *map_sources(at.ctx).writes))
        refusals_.add();
}

bool ButtonRemapPage::take_user_hold(UserHold hold, PageCall& at) {
    TASTY_SEAT_BODY(ButtonRemapPage);
    if (hold == UserHold::Began) {
        if (leaving() || reset_ != Reset::None)
            return false;
        name_device_(run_.device().is_bound() ? run_.device() : run_.touched(), at);
        if (!entry_)
            return false;
        reset_ = Reset::Held;
        return true;
    }
    if (reset_ != Reset::Held)
        return false;
    run_.disarm(at);
    forget_(at);
    reset_ = Reset::Done;
    return true;
}

Transition ButtonRemapPage::handle(const UiEvent& ev, PageCall& at) {
    TASTY_SEAT_BODY(ButtonRemapPage);
    if (leaving())
        menu_owed_ = menu_owed_ || ev.buttons.intersects({UiEvent::Menu});
    if (phase_ == Phase::Source
        && reset_ == Reset::None
        && !ev.raw.is_release()
        && svc::EvdevCode::of(ev.raw) == kUserTapKey)
        leave_(Ending::Finish, at);
    return Transition{};
}

bool ButtonRemapPage::walk(PageWalk& out, const PageView&) const {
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
    for (const RowIndex index : rows(kFullOsdRows)) {
        const proto::OsdRow row = osd_row_at(index.before());
        const bool last = row == last_osd_row(kFullOsdRows);
        std::string text = box_text(row);

        if (index != RowIndex{} && index.before() <= prompts.size())
            text = prompts[row_after(index.before() - kOneRow)];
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
