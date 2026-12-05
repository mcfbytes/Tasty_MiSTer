// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>

#include "app/fb_view.h"
#include "app/hd_rect.h"
#include "app/output_size.h"
#include "app/row_bytes.h"
#include "hal/fb_layout.h"
#include "hal/fb_scanout_caps.h"
#include "infra/byte_count.h"

namespace mister::app::hd {

inline constexpr hal::FbLayout kCanvasLayout = hal::FbLayout::of(
    hal::FbFormat::Rgb565,
    hal::ChannelOrder::Rgb
);

struct HdSlots {
    hal::FbLayout layout = kCanvasLayout;
    RowBytes stride{};
    std::array<std::uint32_t, 2> offset{};
    hal::LiveWrites live_writes = hal::LiveWrites::Tolerated;

    [[nodiscard]] static constexpr HdSlots past_header(
        hal::FbLayout layout,
        RowBytes stride,
        infra::ByteCount second,
        hal::LiveWrites live
    ) noexcept {
        return HdSlots{
            layout,
            stride,
            {kFramebufferPageBytes, static_cast<std::uint32_t>(second.size())},
            live
        };
    }
};

struct HdSurface {
    std::uint32_t w = 0;
    std::uint32_t h = 0;
    HdSlots slots{};

    [[nodiscard]] constexpr OutputSize size() const noexcept {
        return OutputSize{OutputPixels::of(w), OutputPixels::of(h)};
    }

    [[nodiscard]] constexpr HdRect bounds() const noexcept { return size().bounds(); }

    [[nodiscard]] constexpr std::size_t canvas_pixels() const noexcept {
        return std::size_t{w} * std::size_t{h};
    }

    [[nodiscard]] constexpr std::size_t canvas_bytes() const noexcept {
        return canvas_pixels() * kRgb565PixelBytes;
    }

    [[nodiscard]] constexpr PixelBytes slot_pixel_bytes() const noexcept {
        return PixelBytes::of(slots.layout.pixel_bytes());
    }

    [[nodiscard]] constexpr bool slot_stride_ok() const noexcept {
        return slots.stride.holds(w, slot_pixel_bytes());
    }

    [[nodiscard]] constexpr std::size_t slot_bytes() const noexcept {
        return rows_span(slots.stride, h);
    }

    [[nodiscard]] constexpr std::size_t slot_byte_offset(
        std::uint32_t x,
        std::uint32_t y
    ) const noexcept {
        return row_start(slots.stride, y) + slot_pixel_bytes().span(x);
    }
};

[[nodiscard]] constexpr std::optional<hal::FbLayout> slot_layout(
    const hal::FbScanoutCaps& caps
) noexcept {
    if (caps.reads(kCanvasLayout))
        return kCanvasLayout;
    for (const hal::FbLayout& l : caps.layouts) {
        if (l.format == hal::FbFormat::Argb8888)
            return l;
    }
    return std::nullopt;
}

enum class HdUnder : std::uint8_t { FrontEnd, Core };

[[nodiscard]] constexpr std::optional<HdSurface> fit_surface(
    std::size_t region_len,
    OutputSize out,
    const hal::FbScanoutCaps& caps,
    HdUnder under = HdUnder::FrontEnd
) noexcept {

    constexpr std::uint64_t kFullPixels = 1920u * 1080u;
    constexpr std::uint32_t kBigOutputScale = 2;

    constexpr std::uint32_t kMinWidth = 320, kMinHeight = 240;
    constexpr std::size_t kRowAlign = 16;
    if (out.empty())
        return std::nullopt;
    const std::optional<hal::FbLayout> layout = slot_layout(caps);
    if (!layout || caps.slot_pitch.empty())
        return std::nullopt;
    OutputSize size = out;
    if (size.area() > PixelCount::truncating(kFullPixels))
        size = size.divided_by(kBigOutputScale);
    constexpr std::uint32_t kHalved = 2;
    if (under == HdUnder::Core
        && caps.core_scale == hal::CoreScale::Halved
        && caps.fit == hal::FbFit::FillsOutput)
        size = size.divided_by(kHalved);

    const auto [w, h] = fb_axis_words(size.w, size.h);
    if (w < kMinWidth || h < kMinHeight)
        return std::nullopt;
    if (w > std::numeric_limits<std::uint16_t>::max())
        return std::nullopt;
    if (caps.max_width && os::ScreenColumns{w} > *caps.max_width)
        return std::nullopt;
    if (caps.max_height && os::ScreenLines{h} > *caps.max_height)
        return std::nullopt;
    const RowBytes stride = PicturePixels::of(w).aligned_row(
        PixelBytes::of(layout->pixel_bytes()),
        RowAlign::of(kRowAlign),
        caps.stride_grid
    );
    const auto bytes = infra::ByteCount::of(rows_span(stride, h));
    const infra::ByteCount slot1 = infra::affine::rounded_up_to(bytes, caps.slot_pitch)
        + infra::ByteCount::of(kFramebufferPageBytes);
    if (slot1 + bytes > infra::ByteCount::of(region_len))
        return std::nullopt;
    if (slot1 > infra::ByteCount::of(std::numeric_limits<std::uint32_t>::max()))
        return std::nullopt;
    return HdSurface{
        .w = w,
        .h = h,
        .slots = HdSlots::past_header(*layout, stride, slot1, caps.live_writes)
    };
}

}
