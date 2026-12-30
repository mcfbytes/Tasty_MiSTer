// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string_view>

#include "app/mt32_sound.h"
#include "app/mt32_usb_desk.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"

namespace mister::ui {

class Mt32UsbRows {
    TASTY_SEAT_RESIDENT(Ui);

public:
    enum class Item : std::uint8_t { Enable, Synth, Rom, Soundfont, Stereo, Reboot, Back, kCount };

    explicit Mt32UsbRows(infra::OptRef<app::Mt32UsbDesk> desk) noexcept : desk_(desk) {}

    [[nodiscard]] bool offered(Item item) const noexcept;

    void act(Item item, app::Mt32Step dir) const;

private:
    infra::OptRef<app::Mt32UsbDesk> desk_;
};

[[nodiscard]] std::string_view mt32_synth_name(app::Mt32Synth synth) noexcept;
[[nodiscard]] std::string_view mt32_rom_name(app::Mt32Rom rom) noexcept;

}
