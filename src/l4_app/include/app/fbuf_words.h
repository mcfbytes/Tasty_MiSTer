// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>

#include "hal/fb_layout.h"
#include "hal/fb_picture.h"
#include "hal/fb_scan_box.h"
#include "hal/link_halves.h"
#include "hal/types.h"

namespace mister::app {

[[nodiscard]] constexpr hal::LinkWord fbuf_format_word(hal::FbLayout layout) noexcept {

    constexpr hal::LinkWord kFmt565{0b00100};
    constexpr hal::LinkWord kFmt1555{0b01100};
    constexpr hal::LinkWord kFmt8888{0b00110};
    constexpr hal::LinkWord kFmtPal8{0b00011};
    constexpr hal::LinkWord kFmtRxB{0b10000};
    constexpr hal::LinkWord kFbEn{0x8000};
    hal::LinkWord word = kFbEn;
    switch (layout.format) {
        case hal::FbFormat::Argb8888:
            word = word.with(kFmt8888);
            break;
        case hal::FbFormat::Argb1555:
            word = word.with(kFmt1555);
            break;
        case hal::FbFormat::Rgb565:
            word = word.with(kFmt565);
            break;
        case hal::FbFormat::Pal8:
            word = word.with(kFmtPal8);
            break;
    }
    return layout.order == hal::ChannelOrder::Bgr ? word.with(kFmtRxB) : word;
}

[[nodiscard]] constexpr std::array<hal::LinkWord, 10> fbuf_words(
    const hal::FbPicture& picture,
    hal::FabricAddr core_at
) noexcept {
    const hal::LinkHalves addr = core_at.halves();
    const hal::FbScanBox& box = picture.window;
    return {
        fbuf_format_word(picture.layout),
        addr.low,
        addr.high,
        hal::LinkWord::low_half_of(picture.width),
        hal::LinkWord::low_half_of(picture.height),
        hal::LinkWord::low_half_of(box.x0),
        hal::LinkWord::low_half_of(box.x1),
        hal::LinkWord::low_half_of(box.y0),
        hal::LinkWord::low_half_of(box.y1),
        hal::LinkWord::low_half_of(picture.stride),
    };
}

}
