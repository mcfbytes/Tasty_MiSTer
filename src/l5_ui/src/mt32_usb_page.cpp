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
constexpr std::array<std::string_view, 4>
    kSynthNames{"Munt", "FluidSynth", "Nuked-SC55", "Nuked-MT32"};
constexpr std::array<std::string_view, 3> kRomNames{"MT-32 Old", "MT-32 New", "CM-32L"};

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

void Mt32UsbPage::on_enter(PageContext& ctx) {
    TASTY_SEAT_BODY(Mt32UsbPage);
    desk_ = ctx.mt32;
    sel_ = Item::Enable;
}

bool Mt32UsbPage::selectable_(Item item) const noexcept {
    if (item == Item::Enable || item == Item::Back)
        return true;
    if (!desk_ || !desk_->enabled())
        return false;
    if (item == Item::Rom)
        return desk_->synth() == app::Mt32Synth::Munt;
    if (item == Item::Soundfont)
        return desk_->synth() == app::Mt32Synth::FluidSynth;
    return true;
}

MenuMask Mt32UsbPage::mask() const {
    TASTY_SEAT_BODY(Mt32UsbPage);
    MenuMask m{};
    for (const Item item : kItems)
        if (selectable_(item))
            m = m.with(row_of(item));
    return m;
}

void Mt32UsbPage::set_selection(RowIndex i) {
    TASTY_SEAT_BODY(Mt32UsbPage);
    for (const Item item : kItems)
        if (row_of(item) == i)
            sel_ = item;
}

RowIndex Mt32UsbPage::selection() const {
    TASTY_SEAT_BODY(Mt32UsbPage);
    return row_of(sel_);
}

infra::Tally Mt32UsbPage::refusals() const noexcept {
    TASTY_SEAT_BODY(Mt32UsbPage);
    return desk_ ? desk_->refusals() : infra::Tally{};
}

std::string Mt32UsbPage::text_(Item item) const {
    const bool on = desk_ && desk_->enabled();
    const app::Mt32Synth synth = desk_ ? desk_->synth() : app::Mt32Synth::NotSet;
    switch (item) {
        case Item::Enable:
            return std::format(" USB Control:         {}", on ? "On" : "Off");
        case Item::Synth: {
            const std::string_view name = synth == app::Mt32Synth::NotSet
                ? std::string_view{"Not set"}
                : kSynthNames[infra::ordinal(synth)];
            return std::format(" Synthesizer:   {}", name);
        }
        case Item::Rom:
            return std::format(
                " Munt ROM:      {}",
                kRomNames[infra::ordinal(desk_ ? desk_->rom() : app::Mt32Rom{})]
            );
        case Item::Soundfont:
            return std::format(
                " SoundFont:          {}",
                (desk_ ? desk_->soundfont() : app::Mt32SoundFont{}).text().c_str()
            );
        case Item::Stereo:
            return std::format(
                " Reversed Stereo:    {}",
                desk_ && desk_->reversed_stereo() ? "On" : "Off"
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

bool Mt32UsbPage::walk(PageWalk& out) const {
    TASTY_SEAT_BODY(Mt32UsbPage);
    (void)out.page.title.assign(kTitle);
    out.title_arrow = OsdRenderer::kArrowNone;
    const RowCount height = osd_height();
    for (const RowIndex r : rows(height)) {
        const proto::OsdRow at = osd_row_at(r.before());
        std::string text{};
        ClassicMarks marks{};
        for (const Item item : kItems) {
            if (kRows[infra::ordinal(item)] != at)
                continue;
            text = text_(item);
            marks.inverted = item == sel_;
            marks.stippled = !selectable_(item);
        }
        PageRow row;
        row.classic = classic_row(at, text, marks);
        if (!out.push(row))
            break;
    }
    return true;
}

Transition Mt32UsbPage::handle(const UiEvent& ev) {
    TASTY_SEAT_BODY(Mt32UsbPage);
    const OptionsKeys k = OptionsKeys::of(ev);
    if (k.menu || k.back || (k.select && sel_ == Item::Back))
        return Transition::pop();
    if (!desk_ || !(k.select || k.plus || k.minus) || !selectable_(sel_))
        return Transition{};
    const app::Mt32Step dir = k.minus ? app::Mt32Step::Back : app::Mt32Step::Next;
    switch (sel_) {
        case Item::Enable:
            if (k.select)
                desk_->toggle_enabled();
            break;
        case Item::Synth:
            desk_->step_synth(dir);
            break;
        case Item::Rom:
            desk_->step_rom(dir);
            break;
        case Item::Soundfont:
            desk_->step_soundfont(dir);
            break;
        case Item::Stereo:
            desk_->toggle_stereo();
            break;
        case Item::Reboot:
            if (!k.select || !desk_->usb_midi())
                break;
            desk_->reboot();
            return Transition::pop();
        case Item::Back:
        case Item::kCount:
            break;
    }
    return Transition{};
}

}
