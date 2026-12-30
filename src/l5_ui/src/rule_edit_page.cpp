// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/rule_edit_page.h"

#include <linux/input-event-codes.h>

#include <algorithm>
#include <cstddef>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include "app/recents/ui_write_lane.h"
#include "infra/message_sum.h"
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

using app::input::ChordHold;
using Field = RuleEditPage::Field;

constexpr std::string_view kListTitle = "Advanced";
constexpr std::string_view kCaptureTitle = "Set Hotkey";
constexpr std::string_view kClearing = "          Clearing";
constexpr svc::EvdevCode kClearKey{KEY_ESC};

constexpr RowIndex row_of(Field f) noexcept {
    return RowIndex::truncating(infra::ordinal(f));
}

constexpr RowCount kFields = row_of(Field::kCount).before();

std::string field_row(
    std::string_view label,
    std::string value,
    std::size_t columns,
    std::string_view arrows
) {
    if (value.size() < columns)
        value.resize(columns, ' ');
    return std::string{label}.append(value).append(arrows);
}

}

struct RuleEditPage::Face {
    std::vector<std::string> rows;
    std::optional<RowIndex> stippled{};
    bool cursor = true;
    bool side_glyphs = true;
};

RuleEditPage::RuleEditPage(Spec spec, PageCall& at)
    : spec_(std::move(spec)),
      buttons_(spec_.j_names) {
    TASTY_SEAT_BODY(RuleEditPage);
    const app::input::DeviceRoster* roster = at.ctx.controllers ? at.ctx.controllers->roster()
                                                                : nullptr;
    const infra::OptRef<const app::input::RosterEntry> e = roster
        ? roster->find(spec_.device)
        : infra::OptRef<const app::input::RosterEntry>{};
    if (e) {
        numbering_ = svc::input::DeviceIndexMaps::of(e->key_bits, e->abs_bits);
        doc_.emplace(
            AdvancedDoc::load(*e, spec_.core, map_sources(at.ctx), autofire_rates_of(at.ctx))
        );
        const svc::input::AdvancedRule held = doc_->rule(spec_.slot);
        if (held.live()) {
            rule_ = held;
            from_ = spec_.slot;
        }
    }
    show_(Screen::Fields, row_of(Field::Chord), at);
}

void RuleEditPage::on_exit(PageCall& at) noexcept {
    TASTY_SEAT_BODY(RuleEditPage);
    run_.disarm(at);
}

PageId RuleEditPage::id() const {
    TASTY_SEAT_BODY(RuleEditPage);
    return PageId::AdvancedMapEdit;
}

PageFacts RuleEditPage::facts() const {
    TASTY_SEAT_BODY(RuleEditPage);
    PageFacts f{};
    f.wake_every_round = capturing_() || redraw_;
    f.allows_global_hotkeys = !capturing_();
    return f;
}

RowIndex RuleEditPage::selection() const {
    TASTY_SEAT_BODY(RuleEditPage);
    return nav_.index();
}

infra::Tally RuleEditPage::refusals() const noexcept {
    TASTY_SEAT_BODY(RuleEditPage);
    return refusals_;
}

bool RuleEditPage::keys_only_(const PageView& at) const noexcept {
    const app::input::DeviceRoster* roster = at.ctx.controllers ? at.ctx.controllers->roster()
                                                                : nullptr;
    const bool emulating = roster != nullptr && roster->kbd_emu != svc::input::KbdEmu::Off;
    return rule_.live() && rule_.inputs.front().is_key() && !emulating;
}

void RuleEditPage::show_(Screen screen, RowIndex cursor, PageCall& at) {
    redraw_ = capturing_();
    screen_ = screen;
    clearing_ = false;
    first_line_ = RowIndex{};
    switch (screen) {
        case Screen::Fields: {
            const MenuMask all = dense_mask(kFields);
            nav_.set_mask(keys_only_(at.view()) ? all.without(row_of(Field::Buttons)) : all);
            break;
        }
        case Screen::Buttons:
            nav_.set_mask(dense_mask(RowCount::truncating(buttons_.listed().size())));
            break;
        case Screen::CaptureChord:
        case Screen::CaptureKeys:
            return;
    }
    nav_.set_index(cursor);
}

void RuleEditPage::follow_cursor_() noexcept {
    const RowIndex at = nav_.index();
    if (at < first_line_ || at == RowIndex{}) {
        first_line_ = at;
    } else if (at >= first_line_ + osd_height()) {
        first_line_ = row_after(at.next().before() - osd_height());
    }
}

svc::input::AdvancedCodes& RuleEditPage::side_() noexcept {
    return screen_ == Screen::CaptureKeys ? rule_.outputs : rule_.inputs;
}

void RuleEditPage::start_capture_(Screen screen, PageCall& at) {
    if (!doc_ || !run_.arm(at)) {
        refusals_.add();
        return;
    }
    show_(screen, nav_.index(), at);
    side_() = {};
    captured_ = true;
}

void RuleEditPage::end_capture_(const svc::input::AdvancedCodes& codes, PageCall& at) {
    run_.disarm(at);
    side_() = codes;
    show_(Screen::Fields, nav_.index(), at);
}

void RuleEditPage::clear_capture_(PageCall& at) {
    run_.disarm(at);
    side_() = {};
    clearing_ = true;
}

Transition RuleEditPage::on_tick(PageCall& at) {
    TASTY_SEAT_BODY(RuleEditPage);
    redraw_ = false;
    if (clearing_)
        show_(Screen::Fields, nav_.index(), at);
    if (!capturing_())
        return Transition{};
    const os::RawMonotonicClock::time_point now = at.ctx.clock
        ? at.ctx.clock->now()
        : os::RawMonotonicClock::time_point{};
    run_.poll(now, at);
    const bool closed = run_.side().closed;
    if (run_.held_long(now) == ChordHold::Menu || (closed && run_.is_only(kClearKey))) {
        clear_capture_(at);
    } else if (closed) {
        end_capture_(run_.side().codes, at);
    }
    return Transition{};
}

Transition RuleEditPage::keep_(const svc::input::AdvancedRule& rule, PageCall& at) {
    if (!doc_) {
        refusals_.add();
    } else if (
        doc_->store(from_, rule)
        && (!map_sources(at.ctx).writes || !doc_->save(*map_sources(at.ctx).writes))
    ) {
        refusals_.add();
    }
    return Transition::pop();
}

Transition RuleEditPage::handle(const UiEvent& ev, PageCall& at) {
    TASTY_SEAT_BODY(RuleEditPage);
    if (clearing_)
        show_(Screen::Fields, nav_.index(), at);
    if (capturing_())
        return Transition{};
    if (ev.buttons.intersects({UiEvent::Up | UiEvent::Down})) {
        (void)nav_.move(
            ev.buttons.intersects({UiEvent::Up}) ? Navigator::Direction::Up
                                                 : Navigator::Direction::Down
        );
        follow_cursor_();
        return Transition{};
    }
    if (screen_ == Screen::Fields)
        return field_key_(ev, at);
    button_key_(ev, at);
    return Transition{};
}

Transition RuleEditPage::field_key_(const UiEvent& ev, PageCall& at) {
    if (ev.buttons.intersects({UiEvent::Back | UiEvent::Menu}))
        return keep_(rule_, at);
    const bool select = ev.buttons.intersects({UiEvent::Select});
    switch (nav_.index().enumerator<Field>()) {
        case Field::Chord:
            if (select)
                start_capture_(Screen::CaptureChord, at);
            break;
        case Field::Keys:
            if (select)
                start_capture_(Screen::CaptureKeys, at);
            break;
        case Field::Buttons: {
            const bool right = ev.buttons.intersects({UiEvent::Right});
            const bool left = ev.buttons.intersects({UiEvent::Left});
            const bool one = rule_.buttons == rule_.buttons.lowest();
            if (select) {
                show_(Screen::Buttons, RowIndex{}, at);
            } else if (one && (left || right)) {
                rule_.buttons = buttons_.beside(
                    rule_.buttons,
                    right ? CycleDir::Next : CycleDir::Back
                );
            }
            break;
        }
        case Field::Rate:
            if (!doc_)
                break;
            if (select || ev.buttons.intersects({UiEvent::Plus})) {
                rule_.autofire = doc_->rate_after(rule_.autofire);
            } else if (ev.buttons.intersects({UiEvent::Minus})) {
                rule_.autofire = doc_->rate_before(rule_.autofire);
            }
            break;
        case Field::Delete:
            if (select)
                return keep_(svc::input::AdvancedRule{}, at);
            break;
        case Field::Done:
            if (select)
                return keep_(rule_, at);
            break;
        case Field::kCount:
            break;
    }
    return Transition{};
}

void RuleEditPage::button_key_(const UiEvent& ev, PageCall& at) {
    if (ev.buttons.intersects({UiEvent::Back | UiEvent::Menu})) {
        show_(Screen::Fields, row_of(Field::Buttons), at);
        return;
    }
    if (!ev.buttons.intersects({UiEvent::Select}))
        return;
    const std::vector<CoreButtonNames::Listed> listed = buttons_.listed();
    const infra::OptRef<const CoreButtonNames::Listed>
        pos = RowSpan<const CoreButtonNames::Listed>{listed}.find(nav_.index());
    if (pos)
        rule_.buttons = rule_.buttons.differing(pos->bit);
}

RuleEditPage::Face RuleEditPage::fields_face_(const PageView& at) const {

    constexpr std::size_t kValue = 20;
    constexpr std::size_t kButtonsValue = 17;
    Face f{};
    f.rows = {
        field_row(" Input Hotkey(s) ", rule_codes_text(rule_.inputs, numbering_), kValue, "\x16"),
        field_row(" Core Button(s): ", buttons_.text_of(rule_.buttons), kButtonsValue, "\x10 \x11"),
        field_row(" Output(s): ", rule_codes_text(rule_.outputs, numbering_), kValue, "\x16"),
        field_row(
            " Autofire : ",
            doc_ ? doc_->label_of(rule_.autofire) : std::string{},
            kValue,
            "\x16"
        ),
        " Delete",
        " Done"
    };
    if (keys_only_(at))
        f.stippled = row_of(Field::Buttons);
    return f;
}

RuleEditPage::Face RuleEditPage::buttons_face_() const {
    Face f{};
    for (const CoreButtonNames::Listed& b : buttons_.listed())
        f.rows.push_back((rule_.buttons.any(b.bit) ? "* " : "  ") + std::string{b.name});
    return f;
}

RuleEditPage::Face RuleEditPage::capture_face_() const {
    const bool any_device = screen_ == Screen::CaptureChord || !rule_.inputs.front().is_key();
    Face f{};
    f.cursor = false;
    f.side_glyphs = false;
    f.rows = {
        "",
        "",
        "",
        "",
        info_box_top(),
        info_box_line(any_device ? "Press button(s) on joypad" : ""),
        info_box_line(any_device ? "or key(s) on keyboard" : "Press Keyboard key(s)"),
        info_box_line(""),
        info_box_line("Esc \x16 Clear"),
        info_box_line("Menu-hold \x16 Clear"),
        info_box_bottom(),
        clearing_ ? std::string{kClearing} : centred_codes_text(run_.side().pressed(), numbering_)
    };
    return f;
}

bool RuleEditPage::walk(PageWalk& out, const PageView& at) const {
    TASTY_SEAT_BODY(RuleEditPage);
    (void)out.page.title.assign(captured_ ? kCaptureTitle : kListTitle);
    out.title_arrow = OsdRenderer::kArrowNone;
    const Face face = capturing_()   ? capture_face_()
        : screen_ == Screen::Buttons ? buttons_face_()
                                     : fields_face_(at);
    const RowSpan<const std::string> lines{face.rows};
    for (const RowIndex row_no : rows(kFullOsdRows)) {
        const proto::OsdRow row = osd_row_at(row_no.before());
        const RowIndex line = first_line_ + row_no.before();
        const infra::OptRef<const std::string> text = lines.find(line);
        std::optional<Glyph> side;
        if (face.side_glyphs && row_no == RowIndex{} && first_line_ != RowIndex{})
            side = Glyph::ArrowUp;
        if (face.side_glyphs && row == last_osd_row(kFullOsdRows))
            side = Glyph::ArrowDown;
        const bool grey = face.stippled == line;
        PageRow r;
        r.classic = classic_row(
            row,
            text ? std::string_view{*text} : std::string_view{},
            {.inverted = face.cursor && text && line == nav_.index() && !grey,
             .stippled = grey,
             .leftchar = side,
             .arrow = OsdRenderer::kArrowNone}
        );
        if (!out.push(r))
            break;
    }
    return true;
}

}
