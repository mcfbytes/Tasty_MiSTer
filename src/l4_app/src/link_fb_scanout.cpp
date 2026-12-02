// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/link_fb_scanout.h"

#include <array>
#include <cstdint>
#include <optional>

#include "hal/link_halves.h"
#include "os/types.h"

namespace mister::app {
namespace {

constexpr std::uint16_t kFmt565 = 0b00100;
constexpr std::uint16_t kFmt1555 = 0b01100;
constexpr std::uint16_t kFmt8888 = 0b00110;
constexpr std::uint16_t kFmtPal8 = 0b00011;
constexpr std::uint16_t kFmtRxB = 0b10000;
constexpr std::uint16_t kFbEn = 0x8000;

hal::LinkWord format_word(hal::FbLayout layout) noexcept {
    std::uint16_t sc = 0;
    switch (layout.format) {
        case hal::FbFormat::Argb8888:
            sc = kFmt8888;
            break;
        case hal::FbFormat::Argb1555:
            sc = kFmt1555;
            break;
        case hal::FbFormat::Rgb565:
            sc = kFmt565;
            break;
        case hal::FbFormat::Pal8:
            sc = kFmtPal8;
            break;
    }
    if (layout.order == hal::ChannelOrder::Bgr)
        sc |= kFmtRxB;
    return hal::LinkWord{static_cast<std::uint16_t>(kFbEn | sc)};
}

hal::LinkWord field_word(std::uint32_t n) noexcept {
    return hal::LinkHalves::of(n).low;
}

}

Ex<void> LinkFbScanout::show(const hal::FbPicture& picture) {
    TASTY_SEAT_BODY(LinkFbScanout);
    const std::optional<hal::FabricAddr> core_at = aperture_.fabric_of(picture.first_pixel);
    if (!core_at) {
        return std::unexpected(picture.first_pixel.refusal(Errc::aperture_range, ERR_SITE()));
    }
    const hal::LinkHalves addr = core_at->halves();
    const hal::FbScanBox& box = picture.window;
    const std::array<hal::LinkWord, 10> words{
        format_word(picture.layout),
        addr.low,
        addr.high,
        field_word(picture.width.v),
        field_word(picture.height.v),
        field_word(box.x0.v),
        field_word(box.x1.v),
        field_word(box.y0.v),
        field_word(box.y1.v),
        field_word(picture.stride.v),
    };
    return wire_.publish(proto::UioOp::SetFbuf, words);
}

Ex<void> LinkFbScanout::show_core() {
    TASTY_SEAT_BODY(LinkFbScanout);
    const std::array<hal::LinkWord, 1> off{hal::LinkWord{}};
    return wire_.publish(proto::UioOp::SetFbuf, off);
}

}
