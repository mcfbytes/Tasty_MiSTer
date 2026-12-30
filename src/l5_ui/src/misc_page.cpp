// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/misc_page.h"

#include <array>
#include <optional>
#include <string>
#include <string_view>

#include "app/types.h"
#include "ui/draw_classic.h"
#include "ui/osd_renderer.h"
#include "ui/osd_row_layout.h"
#include "ui/page_context.h"
#include "ui/page_row.h"
#include "ui/page_walk.h"
#include "ui/row_cx.h"
#include "ui/ui_event.h"

namespace mister::ui {

namespace {

constexpr std::string_view kTitle = "Misc. Options";
constexpr std::string_view kInfoText = "         Information";
constexpr std::string_view kConfigText = " Config: ";
constexpr std::string_view kExitText = "            exit";

constexpr std::string_view kConfigLabel = "Config";
constexpr std::string_view kExitLabel = "Exit";

constexpr proto::OsdRow kInfoRow{1};
constexpr proto::OsdRow kConfigRow{10};
constexpr proto::OsdRow kCoreVolumeRow{12};
constexpr proto::OsdRow kGlobalVolumeRow{13};
constexpr proto::OsdRow kExitRow{15};

struct ItemRow {
    MiscItem item;
    proto::OsdRow row;
};

constexpr std::array<ItemRow, infra::ordinal(MiscItem::Exit) + 1> kItemRows{{
    {MiscItem::Config, kConfigRow},
    {MiscItem::CoreVolume, kCoreVolumeRow},
    {MiscItem::GlobalVolume, kGlobalVolumeRow},
    {MiscItem::Exit, kExitRow},
}};

[[nodiscard]] std::optional<MiscItem> item_at(proto::OsdRow row) noexcept {
    for (const ItemRow& r : kItemRows) {
        if (r.row == row)
            return r.item;
    }
    return std::nullopt;
}

}

void MiscPage::on_enter(PageCall& at) {
    TASTY_SEAT_BODY(MiscPage);
    sel_ = MiscItem::Exit;
    core_volume_.reset();
    global_volume_.reset();
    if (at.ctx.audio) {
        core_volume_.emplace();
        global_volume_.emplace();
    }
    box_.open(at.ctx);
}

Transition MiscPage::on_tick(PageCall& at) {
    TASTY_SEAT_BODY(MiscPage);
    box_.tick(at.ctx);
    return Transition{};
}

bool MiscPage::shows_(MiscItem item) const {
    if (item == MiscItem::CoreVolume)
        return core_volume_.has_value();
    if (item == MiscItem::GlobalVolume)
        return global_volume_.has_value();
    return true;
}

MiscPage::Shown MiscPage::shown_items_() const {
    Shown o;
    for (const ItemRow& r : kItemRows) {
        if (!shows_(r.item))
            continue;
        o.count.slot_after(o.items) = r.item;
        o.count += kOneRow;
    }
    return o;
}

MiscItem MiscPage::selected_() const {
    const Shown o = shown_items_();
    for (const RowIndex at : rows(o.count)) {
        if (o.view()[at] == sel_)
            return sel_;
    }
    return MiscItem::Exit;
}

RowIndex MiscPage::selection() const {
    TASTY_SEAT_BODY(MiscPage);
    const Shown o = shown_items_();
    const MiscItem want = selected_();
    for (const RowIndex at : rows(o.count)) {
        if (o.view()[at] == want)
            return at;
    }
    return RowIndex{};
}

void MiscPage::set_selection(RowIndex i, PageCall&) {
    TASTY_SEAT_BODY(MiscPage);
    const Shown o = shown_items_();
    if (const infra::OptRef<const MiscItem> item = o.view().find(i))
        sel_ = *item;
}

PageFacts MiscPage::facts() const {
    TASTY_SEAT_BODY(MiscPage);
    PageFacts f = kDefaultPageFacts;
    f.osd_rows = kFullOsdRows;
    f.wake_every_round = true;
    return f;
}

MenuMask MiscPage::mask(const PageView&) const {
    TASTY_SEAT_BODY(MiscPage);
    return dense_mask(shown_items_().count);
}

std::string MiscPage::row_text(proto::OsdRow row, const PageView& at) const {
    TASTY_SEAT_BODY(MiscPage);
    if (row == kExitRow)
        return std::string{kExitText};
    if (row == kInfoRow)
        return std::string{kInfoText};
    if (row == kCoreVolumeRow && core_volume_)
        return core_volume_->classic_text(at);
    if (row == kGlobalVolumeRow && global_volume_)
        return global_volume_->classic_text(at);
    if (row != kConfigRow)
        return box_.row_text(row);

    const app::IniCell::Sample s = at.ctx.ini.sample();
    std::string text{kConfigText};
    text += s.value.index.display_name(s.value.active);
    text.resize(kArrowColumn, ' ');
    text.push_back(glyph_char(Glyph::SubmenuArrow));
    return text;
}

app::hd::PageDescription::Row MiscPage::hd_row_(MiscItem item, const PageView& at) const {
    using Kind = app::hd::PageDescription::RowKind;
    app::hd::PageDescription::Row r{};
    switch (item) {
        case MiscItem::Config: {
            const app::IniCell::Sample s = at.ctx.ini.sample();
            r.kind = Kind::Value;
            (void)r.label.assign(kConfigLabel);
            (void)r.value.assign(s.value.index.display_name(s.value.active));
            break;
        }
        case MiscItem::CoreVolume:
            if (core_volume_)
                r = core_volume_->describe(RowView{.at = at});
            break;
        case MiscItem::GlobalVolume:
            if (global_volume_)
                r = global_volume_->describe(RowView{.at = at});
            break;
        case MiscItem::Exit:
            r.kind = Kind::Action;
            (void)r.label.assign(kExitLabel);
            break;
    }
    r.selected = item == selected_();
    return r;
}

bool MiscPage::walk(PageWalk& out, const PageView& at) const {
    TASTY_SEAT_BODY(MiscPage);
    (void)out.page.title.assign(kTitle);
    out.title_arrow = OsdRenderer::kArrowRight;
    const RowCount height = osd_height();
    const MiscItem sel = selected_();
    (void)out.window(selection(), shown_items_().count);
    for (const RowIndex r : rows(height)) {
        const OsdRow line = osd_row_at(r.before());
        std::optional<MiscItem> item = item_at(line);
        if (item && !shows_(*item))
            item.reset();
        const bool live = item.has_value();
        ClassicMarks marks{};
        marks.inverted = live && *item == sel;
        marks.arrow = line == kExitRow ? OsdRenderer::kArrowRight : OsdRenderer::kArrowNone;
        PageRow row;
        row.classic = classic_row(line, row_text(line, at), marks);
        if (live) {
            row.has_hd = true;
            row.hd = hd_row_(*item, at);
        }
        if (!out.push(row))
            break;
    }
    return true;
}

Transition MiscPage::handle(const UiEvent& ev, PageCall& at) {
    TASTY_SEAT_BODY(MiscPage);
    if (ev.buttons.intersects({UiEvent::Menu}))
        return Transition::leave();

    const MiscItem sel = selected_();

    if (sel == MiscItem::Config && ev.buttons.intersects({UiEvent::Select}))
        return Transition::push(PageId::IniList);

    if (const infra::OptRef<IRow> volume = volume_row_(sel)) {
        if (ev.buttons.intersects({UiEvent::Right | UiEvent::Plus}))
            return volume->step(CycleDir::Next, RowCx{.at = at});
        if (ev.buttons.intersects({UiEvent::Left | UiEvent::Minus}))
            return volume->step(CycleDir::Back, RowCx{.at = at});
        if (ev.buttons.intersects({UiEvent::Select}))
            return volume->select(RowCx{.at = at});
        return Transition{};
    }
    if (ev.buttons.intersects({UiEvent::Select}))
        return Transition::leave();

    if (ev.buttons.intersects({UiEvent::Right}))
        return Transition::core_root();
    return Transition{};
}

infra::OptRef<IRow> MiscPage::volume_row_(MiscItem item) {
    if (item == MiscItem::CoreVolume && core_volume_)
        return infra::OptRef<IRow>{*core_volume_};
    if (item == MiscItem::GlobalVolume && global_volume_)
        return infra::OptRef<IRow>{*global_volume_};
    return {};
}

}
