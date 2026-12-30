// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/config_slots_page.h"

#include <array>
#include <span>
#include <string>
#include <utility>

#include "infra/ascii.h"
#include "ui/draw_classic.h"
#include "ui/osd_renderer.h"
#include "ui/page_ask.h"
#include "ui/page_context.h"
#include "ui/page_row.h"
#include "ui/page_walk.h"
#include "ui/ui_event.h"

namespace mister::ui {

namespace {

constexpr const char kStdBack[] = "            back";
constexpr const char kStartupHeader[] = " Startup config:";
constexpr const char kOtherHeader[] = " Other configs:";

constexpr proto::OsdRow kStartupHeaderRow{1};
constexpr proto::OsdRow kSlotZeroRow{2};
constexpr proto::OsdRow kOtherHeaderRow{4};
constexpr proto::OsdRow kOtherFirstRow{5};

std::string_view plain_label(std::string_view t) noexcept {
    return infra::trim_matches(t, " ");
}

bool blank_text(std::string_view t) noexcept {
    for (char c : t) {
        if (c != ' ')
            return false;
    }
    return true;
}

}

RowCount ConfigSlotsPage::slot_count(const PageView& at) const noexcept {
    return RowCount::of(at.menu.config_slots.count);
}

bool ConfigSlotsPage::selectable(cores::ConfigSlot slot, const PageView& at) const noexcept {
    if (!slot_count(at).contains(app::row_of(slot)))
        return false;
    if (mode_ == Mode::Save)
        return true;
    if (slot == cores::kStartupSlot && !at.menu.config_slots.rules.startup_needs_file)
        return true;
    return at.menu.config_slots.exists.contains(slot);
}

SlotChoice ConfigSlotsPage::choice_of(RowIndex row, const PageView& at) const noexcept {
    if (!slot_count(at).contains(row))
        return SlotChoice{};
    return SlotChoice{config_slot_of(row)};
}

void ConfigSlotsPage::on_enter(PageCall& at) {
    TASTY_SEAT_BODY(ConfigSlotsPage);
    MenuMask m{};
    for (const RowIndex i : rows(slot_count(at.view()))) {
        if (selectable(config_slot_of(i), at.view()))
            m = m.with(i);
    }
    mask_ = m.with(row_after(slot_count(at.view())));
    if (!mask_.contains(sel_))
        sel_ = mask_.lowest().value_or(sel_);
}

void ConfigSlotsPage::ask_slot(cores::ConfigSlot slot, PageCall& at) {
    const bool landed = mode_ == Mode::Load
        ? push_ask(
              at.ctx.ui_requests,
              app::UiRequest::LoadCoreConfig{.slot = slot, .scope = {drawn_}}
          )
        : push_ask(
              at.ctx.ui_requests,
              app::UiRequest::SaveCoreConfig{.slot = slot, .scope = {drawn_}}
          );
    if (!landed)
        refusals_.add();
}

std::optional<cores::ConfigSlot> ConfigSlotsPage::slot_at(
    OsdRow row,
    const PageView& at
) const noexcept {
    const RowCount rows = osd_height();
    if (!osd_rows_of(rows).covers(row) || row == last_osd_row(rows))
        return std::nullopt;
    if (row == kSlotZeroRow)
        return cores::ConfigSlot{0};
    if (row < kOtherFirstRow)
        return std::nullopt;

    const RowCount pos = row_index_of(row) - row_index_of(kOtherFirstRow) + kOneRow;
    if (pos >= slot_count(at))
        return std::nullopt;
    return config_slot_of(row_after(pos));
}

bool ConfigSlotsPage::row_stippled(OsdRow line, const PageView& at) const noexcept {
    const std::optional<cores::ConfigSlot> slot = slot_at(line, at);
    return slot.has_value() && !selectable(*slot, at);
}

std::string ConfigSlotsPage::row_text(OsdRow line, const PageView& at) const {
    TASTY_SEAT_BODY(ConfigSlotsPage);
    const RowCount rows = osd_height();
    if (rows.empty())
        return {};
    if (line == kStartupHeaderRow)
        return kStartupHeader;
    if (line == kOtherHeaderRow)
        return kOtherHeader;
    if (line == last_osd_row(rows))
        return kStdBack;
    const std::optional<cores::ConfigSlot> slot = slot_at(line, at);
    if (!slot)
        return {};

    if (!selectable(*slot, at))
        return "  ";
    const std::string_view preview = at.menu.config_slots.preview[*slot].view();
    return std::string{"  "}
    + std::string(preview.empty() ? at.menu.config_slots.rules.empty_text : preview);
}

bool ConfigSlotsPage::walk(PageWalk& out, const PageView& at) const {
    TASTY_SEAT_BODY(ConfigSlotsPage);
    (void)out.page.title.assign(mode_ == Mode::Load ? "Load Config" : "Save Config");
    (void)out.page.footer.assign(mode_ == Mode::Load ? "A Load" : "A Save");
    out.title_arrow = OsdRenderer::kArrowNone;

    const RowCount height = osd_height();
    const SlotChoice sel = choice_of(sel_, at);

    struct Drawn {
        OsdRow row;
        std::string text;
        std::optional<cores::ConfigSlot> slot;
        bool is_back = false;
    };

    std::array<Drawn, kMaxPageRows> storage{};
    const RowSpan<Drawn> drawn_out{std::span<Drawn>{storage}};
    RowCount drawn_n{};
    RowIndex selected{};
    for (const RowIndex r : rows(height)) {
        const OsdRow line = osd_row_at(r.before());
        std::string text = row_text(line, at);
        if (blank_text(text))
            continue;
        Drawn& d = drawn_out[row_after(drawn_n)];
        d.row = line;
        d.text = std::move(text);
        d.slot = slot_at(line, at);
        d.is_back = line == last_osd_row(height);
        if (d.slot && d.slot == sel.slot)
            selected = row_after(drawn_n);
        if (d.is_back && sel.back())
            selected = row_after(drawn_n);
        drawn_n += kOneRow;
    }

    const app::hd::HdWindow win = out.window(selected, drawn_n);
    const RowSpan<const Drawn> drawn{std::span<const Drawn>{storage}};

    const auto inverted = [&](OsdRow row) {
        const std::optional<cores::ConfigSlot> slot = slot_at(row, at);
        if (slot)
            return slot == sel.slot;
        return row == last_osd_row(height) && sel.back();
    };

    const RowRange window = rows(win.start, win.len);
    for (const RowIndex line : window) {
        const Drawn& d = drawn[line];
        PageRow r;
        r.has_hd = true;
        (void)r.hd.label.assign(plain_label(d.text));
        if (d.slot) {
            r.hd.kind = app::hd::PageDescription::RowKind::Action;
            r.hd.selected = d.slot == sel.slot;
        } else if (d.is_back) {
            r.hd.kind = app::hd::PageDescription::RowKind::Action;
            r.hd.selected = sel.back();
        } else {
            r.hd.kind = app::hd::PageDescription::RowKind::Text;
        }
        r.classic = classic_row(
            d.row,
            d.text,
            {.inverted = inverted(d.row),
             .stippled = row_stippled(d.row, at),
             .arrow = OsdRenderer::kArrowNone}
        );
        if (!out.push(r))
            break;
    }

    const RowRange drawn_rows = rows(drawn_n);
    RowIndex di{};
    for (const RowIndex r : rows(height)) {
        const OsdRow line = osd_row_at(r.before());
        const bool drawn_here = drawn_rows.contains(di) && drawn[di].row == line;
        if (drawn_here && window.contains(di)) {
            di = di.next();
            continue;
        }
        if (drawn_here)
            di = di.next();
        PageRow row;
        row.classic = classic_row(
            line,
            row_text(line, at),
            {.inverted = inverted(line),
             .stippled = row_stippled(line, at),
             .arrow = OsdRenderer::kArrowNone}
        );
        if (!out.push(row))
            break;
    }
    return true;
}

Transition ConfigSlotsPage::handle(const UiEvent& ev, PageCall& at) {
    TASTY_SEAT_BODY(ConfigSlotsPage);
    if (ev.buttons.intersects({UiEvent::Menu | UiEvent::Left})) {
        return Transition::pop();
    }
    if (!ev.buttons.intersects({UiEvent::Select}))
        return Transition{};

    const SlotChoice sel = choice_of(sel_, at.view());
    if (sel.back())
        return Transition::pop();
    if (!selectable(*sel.slot, at.view())) {
        refusals_.add();
        return Transition{};
    }
    ask_slot(*sel.slot, at);
    return mode_ == Mode::Save && at.menu.config_slots.rules.save_returns ? Transition::pop()
                                                                          : Transition::close_all();
}

}
