// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/misc_page.h"

#include <array>
#include <optional>
#include <string>
#include <string_view>

#include "app/types.h"
#include "ui/draw_classic.h"
#include "ui/osd_renderer.h"
#include "ui/page_ask.h"
#include "ui/page_context.h"
#include "ui/page_row.h"
#include "ui/page_walk.h"
#include "ui/row_cx.h"
#include "ui/ui_event.h"

namespace mister::ui {

namespace {

constexpr char kStipple = '\x0b';
constexpr char kXorChar = '\x0c';

constexpr std::string_view kTitle = "Misc. Options";
constexpr std::string_view kInfoText = "         Information";
constexpr std::string_view kConfigText = " Config:";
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

enum : std::size_t { kChoiceCount = svc::kMaxAltInis + 1 };

constexpr std::array<svc::IniChoice, kChoiceCount> kChoices{
    svc::IniChoice::Main,
    svc::IniChoice::Alt1,
    svc::IniChoice::Alt2,
    svc::IniChoice::Alt3
};

}

void MiscPage::on_enter(PageContext& ctx) {
    TASTY_SEAT_BODY(MiscPage);
    asks_ = ctx.ui_requests;
    choice_ = ini_.sample().value.active;
    sel_ = MiscItem::Exit;
    core_volume_.reset();
    global_volume_.reset();
    if (ctx.audio) {
        core_volume_.emplace(*ctx.audio);
        global_volume_.emplace(*ctx.audio);
    }
    box_.open(ctx);
}

Transition MiscPage::on_tick(PageContext& ctx) {
    TASTY_SEAT_BODY(MiscPage);
    box_.tick(ctx);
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

void MiscPage::set_selection(RowIndex i) {
    TASTY_SEAT_BODY(MiscPage);
    const Shown o = shown_items_();
    if (const infra::OptRef<const MiscItem> item = o.view().find(i))
        sel_ = *item;

    if (selected_() != MiscItem::Config)
        choice_ = ini_.sample().value.active;
}

PageFacts MiscPage::facts() const {
    TASTY_SEAT_BODY(MiscPage);
    PageFacts f = kDefaultPageFacts;
    f.osd_rows = kFullOsdRows;
    f.wake_every_round = true;
    return f;
}

MenuMask MiscPage::mask() const {
    TASTY_SEAT_BODY(MiscPage);
    return dense_mask(shown_items_().count);
}

bool MiscPage::present(svc::IniChoice c) const noexcept {
    TASTY_SEAT_BODY(MiscPage);
    return c == svc::IniChoice::Main || ini_.sample().value.has(c);
}

void MiscPage::cycle(bool forward) {
    TASTY_SEAT_BODY(MiscPage);
    const svc::IniCatalog& cat = ini_.sample().value;
    std::size_t at = 0;
    for (std::size_t i = 0; i < kChoiceCount; ++i) {
        if (kChoices[i] == choice_) {
            at = i;
            break;
        }
    }
    for (std::size_t step = 1; step < kChoiceCount; ++step) {
        const std::size_t next = forward ? (at + step) % kChoiceCount
                                         : (at + kChoiceCount - step) % kChoiceCount;
        const svc::IniChoice c = kChoices[next];

        if (c == svc::IniChoice::Main || cat.has(c)) {
            choice_ = c;
            return;
        }
    }
}

std::string MiscPage::row_text(proto::OsdRow row) const {
    TASTY_SEAT_BODY(MiscPage);
    if (row == kExitRow)
        return std::string{kExitText};
    if (row == kInfoRow)
        return std::string{kInfoText};
    if (row == kCoreVolumeRow && core_volume_)
        return core_volume_->classic_text();
    if (row == kGlobalVolumeRow && global_volume_)
        return global_volume_->classic_text();
    if (row != kConfigRow)
        return box_.row_text(row);

    const app::IniCell::Sample s = ini_.sample();
    const svc::IniCatalog& cat = s.value;
    const svc::IniChoice shown = selected_() == MiscItem::Config ? choice_ : cat.active;

    std::string text{kConfigText};
    bool selected_before = false;
    for (const svc::IniChoice c : kChoices) {
        const bool en = present(c);
        const bool selected = en && c == shown;
        if (selected)
            text.push_back(kXorChar);
        text.push_back(' ');
        if (selected_before) {
            text.push_back(kXorChar);
            text.push_back(' ');
        }
        selected_before = selected;
        if (!en)
            text.push_back(kStipple);
        text += cat.index.label_for(c);
        if (!en)
            text.push_back(kStipple);
    }
    text.push_back(' ');
    if (selected_before)
        text.push_back(kXorChar);
    return text;
}

app::hd::PageDescription::Row MiscPage::hd_row_(MiscItem item) const {
    using Kind = app::hd::PageDescription::RowKind;
    app::hd::PageDescription::Row r{};
    switch (item) {
        case MiscItem::Config:
            r.kind = Kind::Value;
            (void)r.label.assign(kConfigLabel);
            (void)r.value.assign(ini_.sample().value.index.label_for(choice_));
            r.steps = true;
            break;
        case MiscItem::CoreVolume:
            if (core_volume_)
                r = core_volume_->describe(RowCx{});
            break;
        case MiscItem::GlobalVolume:
            if (global_volume_)
                r = global_volume_->describe(RowCx{});
            break;
        case MiscItem::Exit:
            r.kind = Kind::Action;
            (void)r.label.assign(kExitLabel);
            break;
    }
    r.selected = item == selected_();
    return r;
}

bool MiscPage::walk(PageWalk& out) const {
    TASTY_SEAT_BODY(MiscPage);
    (void)out.page.title.assign(kTitle);
    out.title_arrow = OsdRenderer::kArrowRight;
    const RowCount height = osd_height();
    const MiscItem sel = selected_();
    (void)out.window(selection(), shown_items_().count);
    for (const RowIndex r : rows(height)) {
        const OsdRow at = osd_row_at(r.before());
        std::optional<MiscItem> item = item_at(at);
        if (item && !shows_(*item))
            item.reset();
        const bool live = item.has_value();
        ClassicMarks marks{};
        marks.inverted = live && *item == sel;
        marks.arrow = at == kExitRow ? OsdRenderer::kArrowRight : OsdRenderer::kArrowNone;
        PageRow row;
        row.classic = classic_row(at, row_text(at), marks);
        if (live) {
            row.has_hd = true;
            row.hd = hd_row_(*item);
        }
        if (!out.push(row))
            break;
    }
    return true;
}

Transition MiscPage::handle(const UiEvent& ev) {
    TASTY_SEAT_BODY(MiscPage);
    if (ev.buttons.intersects({UiEvent::Menu}))
        return Transition::leave();

    const MiscItem sel = selected_();
    if (sel == MiscItem::Config) {
        if (ev.buttons.intersects({UiEvent::Left | UiEvent::Minus})) {
            cycle(false);
            return Transition{};
        }
        if (ev.buttons.intersects({UiEvent::Right | UiEvent::Plus})) {
            cycle(true);
            return Transition{};
        }
        if (ev.buttons.intersects({UiEvent::Select}))
            switch_to_();
        return Transition{};
    }

    if (const infra::OptRef<IRow> volume = volume_row_(sel)) {
        if (ev.buttons.intersects({UiEvent::Right | UiEvent::Plus}))
            return volume->step(CycleDir::Next, RowCx{});
        if (ev.buttons.intersects({UiEvent::Left | UiEvent::Minus}))
            return volume->step(CycleDir::Back, RowCx{});
        if (ev.buttons.intersects({UiEvent::Select}))
            return volume->select(RowCx{});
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

void MiscPage::switch_to_() {
    TASTY_SEAT_BODY(MiscPage);
    (void)push_ask(asks_, app::UiRequest::SwitchIni{.ini = choice_});
}

}
