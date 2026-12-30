// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/mt32_usb_page.h"

#include <array>
#include <format>
#include <string>
#include <string_view>

#include "app/mt32_usb_desk.h"
#include "infra/message_sum.h"
#include "ui/draw_classic.h"
#include "ui/options_keys.h"
#include "ui/osd_renderer.h"
#include "ui/page_context.h"
#include "ui/page_walk.h"
#include "ui/ui_event.h"

namespace mister::ui {

namespace {

using Item = Mt32UsbPage::Item;

constexpr std::string_view kTitle = "mt32-pi Control";
constexpr std::string_view kBack = "            back";

constexpr auto kItems = std::to_array<Item>(
    {Item::Enable, Item::Synth, Item::Rom, Item::Soundfont, Item::Stereo, Item::Reboot, Item::Back}
);
static_assert(kItems.size() == infra::ordinal(Item::kCount), "every item is listed");

constexpr std::array<proto::OsdRow, kItems.size()> kRows{
    proto::OsdRow{1},
    proto::OsdRow{2},
    proto::OsdRow{3},
    proto::OsdRow{4},
    proto::OsdRow{5},
    proto::OsdRow{7},
    proto::OsdRow{15}
};

constexpr RowIndex row_of(Item item) noexcept {
    return RowIndex::truncating(infra::ordinal(item));
}

}

void Mt32UsbPage::on_enter(PageCall&) {
    TASTY_SEAT_BODY(Mt32UsbPage);
    sel_ = Item::Enable;
}

bool Mt32UsbPage::selectable_(Item item, const PageView& at) const noexcept {
    return Mt32UsbRows{at.ctx.mt32}.offered(item);
}

MenuMask Mt32UsbPage::mask(const PageView& at) const {
    TASTY_SEAT_BODY(Mt32UsbPage);
    MenuMask m{};
    for (const Item item : kItems)
        if (selectable_(item, at))
            m = m.with(row_of(item));
    return m;
}

void Mt32UsbPage::set_selection(RowIndex i, PageCall&) {
    TASTY_SEAT_BODY(Mt32UsbPage);
    for (const Item item : kItems)
        if (row_of(item) == i)
            sel_ = item;
}

RowIndex Mt32UsbPage::selection() const {
    TASTY_SEAT_BODY(Mt32UsbPage);
    return row_of(sel_);
}

std::string Mt32UsbPage::text_(Item item, const PageView& at) const {
    const bool on = at.ctx.mt32 && at.ctx.mt32->enabled();
    const app::Mt32Synth synth = at.ctx.mt32 ? at.ctx.mt32->synth() : app::Mt32Synth::NotSet;
    switch (item) {
        case Item::Enable:
            return std::format(" USB Control:         {}", on ? "On" : "Off");
        case Item::Synth:
            return std::format(" Synthesizer:   {}", mt32_synth_name(synth));
        case Item::Rom:
            return std::format(
                " Munt ROM:      {}",
                mt32_rom_name(at.ctx.mt32 ? at.ctx.mt32->rom() : app::Mt32Rom{})
            );
        case Item::Soundfont:
            return std::format(
                " SoundFont:          {}",
                (at.ctx.mt32 ? at.ctx.mt32->soundfont() : app::Mt32SoundFont{}).text().c_str()
            );
        case Item::Stereo:
            return std::format(
                " Reversed Stereo:    {}",
                at.ctx.mt32 && at.ctx.mt32->reversed_stereo() ? "On" : "Off"
            );
        case Item::Reboot:
            return " Reboot mt32-pi";
        case Item::Back:
            return std::string{kBack};
        case Item::kCount:
            break;
    }
    return {};
}

bool Mt32UsbPage::walk(PageWalk& out, const PageView& at) const {
    TASTY_SEAT_BODY(Mt32UsbPage);
    (void)out.page.title.assign(kTitle);
    out.title_arrow = OsdRenderer::kArrowNone;
    const RowCount height = osd_height();
    for (const RowIndex r : rows(height)) {
        const proto::OsdRow line = osd_row_at(r.before());
        std::string text{};
        ClassicMarks marks{};
        for (const Item item : kItems) {
            if (kRows[infra::ordinal(item)] != line)
                continue;
            text = text_(item, at);
            marks.inverted = item == sel_;
            marks.stippled = !selectable_(item, at);
        }
        PageRow row;
        row.classic = classic_row(line, text, marks);
        if (!out.push(row))
            break;
    }
    return true;
}

Transition Mt32UsbPage::handle(const UiEvent& ev, PageCall& at) {
    TASTY_SEAT_BODY(Mt32UsbPage);
    const OptionsKeys k = OptionsKeys::of(ev);
    if (k.menu || k.back || (k.select && sel_ == Item::Back))
        return Transition::pop();
    if (!at.ctx.mt32 || !(k.select || k.plus || k.minus) || !selectable_(sel_, at.view()))
        return Transition{};

    const bool reboot = sel_ == Item::Reboot;
    if ((sel_ == Item::Enable && !k.select) || (reboot && (!k.select || !at.ctx.mt32->usb_midi())))
        return Transition{};
    Mt32UsbRows{at.ctx.mt32}.act(sel_, k.minus ? app::Mt32Step::Back : app::Mt32Step::Next);
    return reboot ? Transition::pop() : Transition{};
}

}
