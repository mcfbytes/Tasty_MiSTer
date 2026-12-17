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

[[nodiscard]] std::optional<Item> item_at_line(RowIndex line) noexcept {
    for (const ItemRow& r : kItems) {
        if (r.line == line)
            return r.kind;
    }
    return std::nullopt;
}

}

void VideoProcPage::on_enter(PageContext& ctx) {
    TASTY_SEAT_BODY(VideoProcPage);
    desk_ref_ = ctx.filters;
    browser_ = ctx.launches.browser;
    audio_.bind(ctx);

    sel_ = Item::Preset;
    first_row_ = RowIndex{};
    track_viewport_();
}

infra::OptRef<app::VideoFilterDesk> VideoProcPage::desk_() const noexcept {
    if (!desk_ref_ || !desk_ref_->available())
        return {};
    return desk_ref_;
}

bool VideoProcPage::horz_on_() const noexcept {
    const infra::OptRef<Desk> d = desk_();
    return d && d->slot_mode(VFilter::Horz).enabled();
}

VideoProcPage::Order VideoProcPage::order_() const {
    Order o;
    const bool classic = tree_ == OsdTree::Classic;
    const bool audio = !classic && audio_.shown();
    const bool video = classic || desk_().has_value();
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

RowCount VideoProcPage::item_count() const {
    TASTY_SEAT_BODY(VideoProcPage);
    return order_().count;
}

std::optional<RowIndex> VideoProcPage::ordinal_of(Item item) const {
    TASTY_SEAT_BODY(VideoProcPage);
    const Order o = order_();
    const RowSpan<const Item> view = o.view();
    for (const RowIndex at : rows(o.count)) {
        if (view[at] == item)
            return at;
    }
    return std::nullopt;
}

VideoProcPage::Item VideoProcPage::selected_item() const {
    TASTY_SEAT_BODY(VideoProcPage);
    if (ordinal_of(sel_))
        return sel_;
    const Order o = order_();
    const infra::OptRef<const Item> first = o.view().find(RowIndex{});
    return first ? *first : Item::Preset;
}

RowIndex VideoProcPage::selection() const {
    TASTY_SEAT_BODY(VideoProcPage);
    return ordinal_of(sel_).value_or(RowIndex{});
}

void VideoProcPage::set_selection(RowIndex i) {
    TASTY_SEAT_BODY(VideoProcPage);
    const Order o = order_();
    if (const infra::OptRef<const Item> item = o.view().find(i))
        sel_ = *item;
    track_viewport_();
}

MenuMask VideoProcPage::mask() const {
    TASTY_SEAT_BODY(VideoProcPage);
    return dense_mask(order_().count);
}

infra::Tally VideoProcPage::refusals() const noexcept {
    TASTY_SEAT_BODY(VideoProcPage);
    return refusals_.sum(audio_.refusals());
}

std::string VideoProcPage::item_text_(Item item) const {
    const ItemRow& r = row_of(item);
    if (r.audio)
        return audio_.classic_text(*r.audio);
    if (!r.desk)
        return std::string{r.classic};
    const FilterRow& row = FilterRow::of(*r.desk);
    const infra::OptRef<const Desk> rd = FilterRow::reading(desk_());
    if (const std::optional<std::string_view> name = row.file(rd))
        return filter_file_row(*name);
    std::string s{!r.classic_off.empty() && !horz_on_() ? r.classic_off : r.classic};
    s.append(row.value(rd));
    return s;
}

bool VideoProcPage::item_stippled_(Item item) const {
    const ItemRow& r = row_of(item);
    if (r.audio)
        return audio_.stippled(*r.audio);
    return r.desk && FilterRow::of(*r.desk).greyed(FilterRow::reading(desk_()));
}

std::string VideoProcPage::line_text(RowIndex line) const {
    TASTY_SEAT_BODY(VideoProcPage);
    const std::optional<Item> item = item_at_line(line);
    return item ? item_text_(*item) : std::string{};
}

bool VideoProcPage::line_stippled(RowIndex line) const {
    TASTY_SEAT_BODY(VideoProcPage);
    const std::optional<Item> item = item_at_line(line);
    return item && item_stippled_(*item);
}

HdRow VideoProcPage::hd_row(RowIndex at) const {
    TASTY_SEAT_BODY(VideoProcPage);
    HdRow row;
    const Order o = order_();
    const infra::OptRef<const Item> found = o.view().find(at);
    if (!found)
        return row;
    const ItemRow& r = row_of(*found);
    if (r.desk) {
        row = FilterRow::of(*r.desk).describe(FilterRow::reading(desk_()));
    } else if (r.audio) {
        row.kind = app::hd::PageDescription::RowKind::Value;
        (void)row.label.assign(audio_.hd_label(*r.audio));
        (void)row.value.assign(audio_.hd_value(*r.audio));
        row.enabled = !audio_.stippled(*r.audio);
        row.steps = AudioFilterRows::hd_steps(*r.audio);
    } else {
        row.kind = app::hd::PageDescription::RowKind::Action;
        (void)row.label.assign(r.hd_label);
        row.enabled = true;
    }
    row.selected = *found == selected_item();
    return row;
}

std::optional<Glyph> VideoProcPage::leftchar_of_(proto::OsdRow row) const noexcept {
    if (row == proto::OsdRow{} && first_row_ != RowIndex{})
        return Glyph::ArrowUp;
    if (row == last_osd_row(osd_height()))
        return Glyph::ArrowDown;
    return std::nullopt;
}

void VideoProcPage::track_viewport_() noexcept {
    const RowCount rows = osd_height();
    if (rows.empty())
        return;
    if (kClassicLines <= rows) {
        first_row_ = RowIndex{};
        return;
    }
    const Item item = selected_item();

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

bool VideoProcPage::walk(PageWalk& out) const {
    TASTY_SEAT_BODY(VideoProcPage);
    (void)out.page.title.assign("Video Processing");
    out.title_arrow = OsdRenderer::kArrowNone;
    const RowCount rows = osd_height();
    if (rows.empty())
        return false;

    const Order o = order_();
    const RowSpan<const Item> items = o.view();
    const Item sel = selected_item();
    const app::hd::HdWindow win = out.window(selection(), o.count);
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
        const std::optional<Item> item = item_at_line(line);
        return classic_row(
            row,
            line_text(line),
            {.inverted = item && *item == sel,
             .stippled = item && item_stippled_(*item),
             .leftchar = leftchar_of_(row),
             .arrow = OsdRenderer::kArrowNone}
        );
    };

    for (const RowIndex at : ui::rows(o.count)) {
        if (!window.contains(at))
            continue;
        PageRow r;
        r.has_hd = true;
        r.hd = hd_row(at);
        const std::optional<RowIndex> line = row_of(items[at]).line;
        if (const std::optional<proto::OsdRow> row = physical(line))
            r.classic = classic(*row, *line);
        if (!out.push(r))
            return true;
    }

    for (const RowIndex at : ui::rows(rows)) {
        const RowIndex line = first_row_ + at.before();
        const std::optional<Item> item = item_at_line(line);
        if (item) {
            const std::optional<RowIndex> ordinal = ordinal_of(*item);
            if (ordinal && window.contains(*ordinal))
                continue;
        }
        PageRow r;
        r.has_hd = false;
        r.classic = classic(osd_row_at(at.before()), line);
        if (!out.push(r))
            break;
    }
    return true;
}

Transition VideoProcPage::handle(const UiEvent& ev) {
    TASTY_SEAT_BODY(VideoProcPage);
    const OptionsKeys keys = OptionsKeys::of(ev);
    if (keys.menu || keys.left)
        return Transition::pop();
    const Item item = selected_item();

    if ((keys.select || keys.recent) && item == Item::Preset)
        return select_(item);
    if (keys.plus || keys.minus) {
        step_(item, keys.plus ? CycleDir::Next : CycleDir::Back);
        return Transition{};
    }
    if (keys.select)
        return select_(item);
    return Transition{};
}

Transition VideoProcPage::select_(Item item) {
    const ItemRow& r = row_of(item);
    if (r.audio)
        return audio_.select(*r.audio);
    if (!r.desk)
        return Transition::pop();
    const infra::OptRef<Desk> d = desk_();
    if (!d)
        return Transition{};
    const FilterRow& row = FilterRow::of(*r.desk);
    if (!row.stock_select(*d))
        return Transition{};
    std::optional<BrowserSession::Request> req = row.select(*d);
    if (!req)
        return Transition{};
    if (!browser_) {
        refusals_.add();
        return Transition{};
    }
    req->host = infra::opt_ref_of(static_cast<IBrowserHost*>(this));
    picking_ = item;
    return browser_->open(PageId::Browser, std::move(*req));
}

void VideoProcPage::step_(Item item, CycleDir dir) {
    const ItemRow& r = row_of(item);
    if (r.audio) {
        audio_.step(*r.audio, dir, tree_);
        return;
    }
    const infra::OptRef<Desk> d = desk_();
    if (!r.desk || !d)
        return;
    const FilterRow& row = FilterRow::of(*r.desk);
    if (row.stock_step(*d, tree_))
        row.step(*d, dir);
}

Transition VideoProcPage::on_picked(const BrowserEntry&, std::string_view path) {
    TASTY_SEAT_BODY(VideoProcPage);
    const infra::OptRef<Desk> d = desk_();
    if (!d) {
        refusals_.add();
        return Transition::pop();
    }
    const ItemRow& r = row_of(picking_);
    if (!r.desk || !FilterRow::of(*r.desk).store(*d, path))
        refusals_.add();
    return Transition::pop();
}

Transition VideoProcPage::on_cancel() {
    TASTY_SEAT_BODY(VideoProcPage);
    return Transition::pop();
}

}
