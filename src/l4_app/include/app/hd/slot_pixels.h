// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

#include "hal/fb_layout.h"

namespace mister::app::hd {

[[nodiscard]] constexpr std::uint32_t widen_565(
    std::uint16_t px,
    hal::ChannelOrder order
) noexcept {
    constexpr unsigned kRedPlace = 11;
    constexpr unsigned kGreenPlace = 5;
    constexpr std::uint32_t kFiveBits = 0x1F;
    constexpr std::uint32_t kSixBits = 0x3F;
    constexpr unsigned kFiveUp = 3, kFiveDown = 2;
    constexpr unsigned kSixUp = 2, kSixDown = 4;
    constexpr unsigned kHighByte = 16, kMidByte = 8;
    constexpr std::uint32_t kOpaque = 0xFF00'0000u;
    const std::uint32_t r5 = (px >> kRedPlace) & kFiveBits;
    const std::uint32_t g6 = (px >> kGreenPlace) & kSixBits;
    const std::uint32_t b5 = px & kFiveBits;
    const std::uint32_t r = (r5 << kFiveUp) | (r5 >> kFiveDown);
    const std::uint32_t g = (g6 << kSixUp) | (g6 >> kSixDown);
    const std::uint32_t b = (b5 << kFiveUp) | (b5 >> kFiveDown);
    const std::uint32_t high = order == hal::ChannelOrder::Bgr ? r : b;
    const std::uint32_t low = order == hal::ChannelOrder::Bgr ? b : r;
    return kOpaque | (high << kHighByte) | (g << kMidByte) | low;
}

constexpr void widen_565_row(
    std::span<const std::uint16_t> src,
    std::span<std::uint32_t> dst,
    hal::ChannelOrder order
) noexcept {
    for (std::size_t i = 0; i < src.size() && i < dst.size(); ++i)
        dst[i] = widen_565(src[i], order);
}

static_assert(widen_565(0xFFFFu, hal::ChannelOrder::Bgr) == 0xFFFF'FFFFu);
static_assert(widen_565(0xF800u, hal::ChannelOrder::Bgr) == 0xFFFF'0000u);
static_assert(widen_565(0xF800u, hal::ChannelOrder::Rgb) == 0xFF00'00FFu);
static_assert(widen_565(0x07E0u, hal::ChannelOrder::Rgb) == 0xFF00'FF00u);
static_assert(widen_565(0x001Fu, hal::ChannelOrder::Bgr) == 0xFF00'00FFu);

}
