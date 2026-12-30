// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/video_proc_page.h"

#include <array>
#include <optional>
#include <span>
#include <string>
#include <utility>

#include "app/video_filter_desk.h"
#include "infra/message_sum.h"
#include "ui/browser_launch.h"
#include "ui/browser_session.h"
#include "ui/draw_classic.h"
#include "ui/filter_row.h"
#include "ui/options_keys.h"
#include "ui/page_context.h"
#include "ui/page_walk.h"
#include "ui/ui_event.h"

namespace mister::ui {

namespace {

using Item = VideoProcPage::Item;
using Desk = app::VideoFilterDesk;
using HdRow = app::hd::PageDescription::Row;
using VFilter = Desk::VFilter;

struct ItemRow {
    Item kind;
    std::optional<FilterRow::Id> desk{};
    std::optional<AudioFilterRows::Row> audio{};
    std::optional<RowIndex> line{};
    std::string_view classic{};

    std::string_view classic_off{};
    std::string_view hd_label{};
};

constexpr auto kItems = std::to_array<ItemRow>({
    {.kind = Item::Preset,
     .desk = FilterRow::Id::Preset,
     .line = RowIndex{0},
     .classic = " Load preset"},
    {.kind = Item::HorzMode,
     .desk = FilterRow::Id::HorzMode,
     .line = RowIndex{2},
     .classic = " Horz filter: ",
     .classic_off = " Video filter: "},
    {.kind = Item::HorzFile, .desk = FilterRow::Id::HorzFile, .line = RowIndex{3}},
    {.kind = Item::VertMode,
     .desk = FilterRow::Id::VertMode,
     .line = RowIndex{5},
     .classic = " Vert filter: "},
    {.kind = Item::VertFile, .desk = FilterRow::Id::VertFile, .line = RowIndex{6}},
    {.kind = Item::ScanMode,
     .desk = FilterRow::Id::ScanMode,
     .line = RowIndex{8},
     .classic = " Scan filter: "},
    {.kind = Item::ScanFile, .desk = FilterRow::Id::ScanFile, .line = RowIndex{9}},
    {.kind = Item::IntlMode,
     .desk = FilterRow::Id::IntlMode,
     .line = RowIndex{11},
     .classic = " Intl filter: "},
    {.kind = Item::IntlFile, .desk = FilterRow::Id::IntlFile, .line = RowIndex{12}},
    {.kind = Item::Gamma,
     .desk = FilterRow::Id::Gamma,
     .line = RowIndex{14},
     .classic = " Gamma correction - "},
    {.kind = Item::GammaFile, .desk = FilterRow::Id::GammaFile, .line = RowIndex{15}},
    {.kind = Item::Mask,
     .desk = FilterRow::Id::Mask,
     .line = RowIndex{17},
     .classic = " Shadow Mask - "},
    {.kind = Item::MaskFile, .desk = FilterRow::Id::MaskFile, .line = RowIndex{18}},
    {.kind = Item::Reset,
     .desk = FilterRow::Id::Reset,
     .line = RowIndex{20},
     .classic = " Reset to Defaults"},

    {.kind = Item::Back, .line = RowIndex{22}, .classic = "            back", .hd_label = "Back"},
    {.kind = Item::AudioEnable, .audio = AudioFilterRows::Row::Enable},
    {.kind = Item::AudioFile, .audio = AudioFilterRows::Row::File},
});

static_assert(infra::rows_are_ordinal(kItems), "every Item names its row, in enumerator order");

[[nodiscard]] consteval bool one_source_each(std::span<const ItemRow> items) {
    for (const ItemRow& r : items) {
        if (r.desk && r.audio)
            return false;
        if ((r.desk || r.audio) && !r.hd_label.empty())
            return false;
    }
    return true;
}

static_assert(one_source_each(kItems), "one source per item; Back alone carries an HD label");

[[nodiscard]] constexpr const ItemRow& row_of(Item item) noexcept {
    return kItems[infra::ordinal(item)];
}

}

std::optional<VideoProcPage::Item> VideoProcPage::item_at_line_(RowIndex line) noexcept {
    for (const ItemRow& r : kItems) {
        if (r.line == line)
            return r.kind;
    }
    return std::nullopt;
}

void VideoProcPage::on_enter(PageCall& at) {
    TASTY_SEAT_BODY(VideoProcPage);

    sel_ = Item::Preset;
    first_row_ = RowIndex{};
    place_selection_(at);
    track_viewport_(at);
}

infra::OptRef<app::VideoFilterDesk> VideoProcPage::desk_(const PageView& at) const noexcept {
    if (!at.ctx.filters || !at.ctx.filters->available())
        return {};
    return at.ctx.filters;
}

bool VideoProcPage::horz_on_(const PageView& at) const noexcept {
    const infra::OptRef<Desk> d = desk_(at);
    return d && d->slot_mode(VFilter::Horz).enabled();
}

VideoProcPage::Order VideoProcPage::order_(const PageView& at) const {
    Order o;
    const bool classic = tree_ == OsdTree::Classic;
    const bool audio = !classic && audio_.shown(at);
    const bool video = classic || desk_(at).has_value();
    for (const ItemRow& r : kItems) {
        const bool in = classic ? r.line.has_value()
                                : (r.desk ? video : (r.audio.has_value() && audio));
        if (!in)
            continue;
        o.count.slot_after(o.items) = r.kind;
        o.count += kOneRow;
    }
    return o;
}

std::optional<RowIndex> VideoProcPage::ordinal_of(Item item, const PageView& at) const {
    TASTY_SEAT_BODY(VideoProcPage);
    const Order o = order_(at);
    const RowSpan<const Item> view = o.view();
    for (const RowIndex row : rows(o.count)) {
        if (view[row] == item)
            return row;
    }
    return std::nullopt;
}

VideoProcPage::Item VideoProcPage::selected_item(const PageView& at) const {
    TASTY_SEAT_BODY(VideoProcPage);
    if (ordinal_of(sel_, at))
        return sel_;
    const Order o = order_(at);
    const infra::OptRef<const Item> first = o.view().find(RowIndex{});
    return first ? *first : Item::Preset;
}

RowIndex VideoProcPage::selection() const {
    TASTY_SEAT_BODY(VideoProcPage);
    return sel_row_;
}

void VideoProcPage::place_selection_(PageCall& at) {
    sel_row_ = ordinal_of(sel_, at.view()).value_or(RowIndex{});
}

void VideoProcPage::on_facts(PageCall& at) {
    TASTY_SEAT_BODY(VideoProcPage);
    place_selection_(at);
}

void VideoProcPage::set_selection(RowIndex i, PageCall& at) {
    TASTY_SEAT_BODY(VideoProcPage);
    const Order o = order_(at.view());
    if (const infra::OptRef<const Item> item = o.view().find(i))
        sel_ = *item;
    place_selection_(at);
    track_viewport_(at);
}

MenuMask VideoProcPage::mask(const PageView& at) const {
    TASTY_SEAT_BODY(VideoProcPage);
    return dense_mask(order_(at).count);
}

infra::Tally VideoProcPage::refusals() const noexcept {
    TASTY_SEAT_BODY(VideoProcPage);
    return refusals_.sum(audio_.refusals());
}

std::string VideoProcPage::item_text_(Item item, const PageView& at) const {
    const ItemRow& r = row_of(item);
    if (r.audio)
        return audio_.classic_text(*r.audio, at);
    if (!r.desk)
        return std::string{r.classic};
    const FilterRow& row = FilterRow::of(*r.desk);
    const infra::OptRef<const Desk> rd = FilterRow::reading(desk_(at));
    if (const std::optional<std::string_view> name = row.file(rd))
        return filter_file_row(*name);
    std::string s{!r.classic_off.empty() && !horz_on_(at) ? r.classic_off : r.classic};
    s.append(row.value(rd));
    return s;
}

bool VideoProcPage::item_stippled_(Item item, const PageView& at) const {
    const ItemRow& r = row_of(item);
    if (r.audio)
        return audio_.stippled(*r.audio, at);
    return r.desk && FilterRow::of(*r.desk).greyed(FilterRow::reading(desk_(at)));
}

std::string VideoProcPage::line_text(RowIndex line, const PageView& at) const {
    TASTY_SEAT_BODY(VideoProcPage);
    const std::optional<Item> item = item_at_line_(line);
    return item ? item_text_(*item, at) : std::string{};
}

HdRow VideoProcPage::hd_row(RowIndex index, const PageView& at) const {
    TASTY_SEAT_BODY(VideoProcPage);
    HdRow row;
    const Order o = order_(at);
    const infra::OptRef<const Item> found = o.view().find(index);
    if (!found)
        return row;
    const ItemRow& r = row_of(*found);
    if (r.desk) {
        row = FilterRow::of(*r.desk).describe(FilterRow::reading(desk_(at)));
    } else if (r.audio) {
        row.kind = app::hd::PageDescription::RowKind::Value;
        (void)row.label.assign(audio_.hd_label(*r.audio));
        (void)row.value.assign(audio_.hd_value(*r.audio, at));
        row.enabled = !audio_.stippled(*r.audio, at);
        row.steps = AudioFilterRows::hd_steps(*r.audio);
    } else {
        row.kind = app::hd::PageDescription::RowKind::Action;
        (void)row.label.assign(r.hd_label);
        row.enabled = true;
    }
    row.selected = *found == selected_item(at);
    return row;
}

std::optional<Glyph> VideoProcPage::leftchar_of_(proto::OsdRow row) const noexcept {
    if (row == proto::OsdRow{} && first_row_ != RowIndex{})
        return Glyph::ArrowUp;
    if (row == last_osd_row(osd_height()))
        return Glyph::ArrowDown;
    return std::nullopt;
}

void VideoProcPage::track_viewport_(PageCall& at) noexcept {
    const RowCount rows = osd_height();
    if (rows.empty())
        return;
    if (kClassicLines <= rows) {
        first_row_ = RowIndex{};
        return;
    }
    const Item item = selected_item(at.view());

    if (item == Item::Preset)
        first_row_ = RowIndex{};
    const std::optional<RowIndex> line = row_of(item).line;
    if (!line)
        return;
    if (*line < first_row_) {
        first_row_ = *line;
    } else if (*line >= first_row_ + rows) {
        first_row_ = *line - rows + kOneRow;
    }
}

bool VideoProcPage::walk(PageWalk& out, const PageView& at) const {
    TASTY_SEAT_BODY(VideoProcPage);
    (void)out.page.title.assign("Video Processing");
    out.title_arrow = OsdRenderer::kArrowNone;
    const RowCount rows = osd_height();
    if (rows.empty())
        return false;

    const Order o = order_(at);
    const RowSpan<const Item> items = o.view();
    const Item sel = selected_item(at);
    const app::hd::HdWindow win = out.window(ordinal_of(sel_, at).value_or(RowIndex{}), o.count);
    const RowRange window = ui::rows(win.start, win.len);
    const RowIndex end_line = row_after(kClassicLines);

    const auto physical = [&](std::optional<RowIndex> line) -> std::optional<proto::OsdRow> {
        if (!line || *line < first_row_ || *line >= end_line)
            return std::nullopt;
        if (*line - first_row_ >= rows)
            return std::nullopt;
        return osd_row_at(*line - first_row_);
    };
    const auto classic = [&](proto::OsdRow row, RowIndex line) {
        const std::optional<Item> item = item_at_line_(line);
        return classic_row(
            row,
            line_text(line, at),
            {.inverted = item && *item == sel,
             .stippled = item && item_stippled_(*item, at),
             .leftchar = leftchar_of_(row),
             .arrow = OsdRenderer::kArrowNone}
        );
    };

    for (const RowIndex index : ui::rows(o.count)) {
        if (!window.contains(index))
            continue;
        PageRow r;
        r.has_hd = true;
        r.hd = hd_row(index, at);
        const std::optional<RowIndex> line = row_of(items[index]).line;
        if (const std::optional<proto::OsdRow> row = physical(line))
            r.classic = classic(*row, *line);
        if (!out.push(r))
            return true;
    }

    for (const RowIndex index : ui::rows(rows)) {
        const RowIndex line = first_row_ + index.before();
        const std::optional<Item> item = item_at_line_(line);
        if (item) {
            const std::optional<RowIndex> ordinal = ordinal_of(*item, at);
            if (ordinal && window.contains(*ordinal))
                continue;
        }
        PageRow r;
        r.has_hd = false;
        r.classic = classic(osd_row_at(index.before()), line);
        if (!out.push(r))
            break;
    }
    return true;
}

Transition VideoProcPage::handle(const UiEvent& ev, PageCall& at) {
    TASTY_SEAT_BODY(VideoProcPage);
    const OptionsKeys keys = OptionsKeys::of(ev);
    if (keys.menu || keys.left)
        return Transition::pop();
    const Item item = selected_item(at.view());

    if ((keys.select || keys.recent) && item == Item::Preset)
        return select_(item, at);
    if (keys.plus || keys.minus) {
        step_(item, keys.plus ? CycleDir::Next : CycleDir::Back, at);
        return Transition{};
    }
    if (keys.select)
        return select_(item, at);
    return Transition{};
}

Transition VideoProcPage::select_(Item item, PageCall& at) {
    const ItemRow& r = row_of(item);
    if (r.audio)
        return audio_.select(*r.audio, at);
    if (!r.desk)
        return Transition::pop();
    const infra::OptRef<Desk> d = desk_(at.view());
    if (!d)
        return Transition{};
    const FilterRow& row = FilterRow::of(*r.desk);
    if (!row.stock_select(*d))
        return Transition{};
    std::optional<BrowserSession::Request> req = row.select(*d);
    if (!req)
        return Transition{};
    if (!at.ctx.launches.browser) {
        refusals_.add();
        return Transition{};
    }
    browsing_ = at.ctx.launches.browser->mint();
    req->ask = browsing_;
    picking_ = item;
    return at.ctx.launches.browser->open(PageId::Browser, std::move(*req));
}

void VideoProcPage::step_(Item item, CycleDir dir, PageCall& at) {
    const ItemRow& r = row_of(item);
    if (r.audio) {
        audio_.step(*r.audio, dir, tree_, at);
        return;
    }
    const infra::OptRef<Desk> d = desk_(at.view());
    if (!r.desk || !d)
        return;
    const FilterRow& row = FilterRow::of(*r.desk);
    if (row.stock_step(*d, tree_))
        row.step(*d, dir);
}

Transition VideoProcPage::on_picked(const BrowserEntry&, std::string_view path, PageCall& at) {
    TASTY_SEAT_BODY(VideoProcPage);
    const infra::OptRef<Desk> d = desk_(at.view());
    if (!d) {
        refusals_.add();
        return Transition::pop();
    }
    const ItemRow& r = row_of(picking_);
    if (!r.desk || !FilterRow::of(*r.desk).store(*d, path))
        refusals_.add();
    return Transition::pop();
}

Transition VideoProcPage::on_cancel(PageCall&) {
    TASTY_SEAT_BODY(VideoProcPage);
    return Transition::pop();
}

std::optional<Transition> VideoProcPage::on_answer(const PopupAnswer& answer, PageCall& at) {
    TASTY_SEAT_BODY(VideoProcPage);
    if (const auto browsed = answer.answering<BrowseAnswer>(browsing_))
        return deliver(*browsed, *this, at);
    return audio_.answer(answer, at);
}

}
