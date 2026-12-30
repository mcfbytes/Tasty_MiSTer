// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/mt32_usb_rows.h"

#include <array>
#include <string_view>

#include "infra/message_sum.h"
#include "infra/prelude.h"

namespace mister::ui {

namespace {

using Item = Mt32UsbRows::Item;

constexpr std::array<std::string_view, 4>
    kSynthNames{"Munt", "FluidSynth", "Nuked-SC55", "Nuked-MT32"};
constexpr std::array<std::string_view, 3> kRomNames{"MT-32 Old", "MT-32 New", "CM-32L"};

}

bool Mt32UsbRows::offered(Item item) const noexcept {
    TASTY_SEAT_BODY(Mt32UsbRows);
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

void Mt32UsbRows::act(Item item, app::Mt32Step dir) const {
    TASTY_SEAT_BODY(Mt32UsbRows);
    if (!desk_)
        return;
    switch (item) {
        case Item::Enable:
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
            desk_->reboot();
            break;
        case Item::Back:
        case Item::kCount:
            break;
    }
}

std::string_view mt32_synth_name(app::Mt32Synth synth) noexcept {
    return synth == app::Mt32Synth::NotSet ? std::string_view{"Not set"}
                                           : kSynthNames[infra::ordinal(synth)];
}

std::string_view mt32_rom_name(app::Mt32Rom rom) noexcept {
    return kRomNames[infra::ordinal(rom)];
}

}
