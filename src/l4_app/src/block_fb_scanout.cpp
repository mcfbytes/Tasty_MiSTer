// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/block_fb_scanout.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <utility>

#include "hal/fb_layout.h"

namespace mister::app {
namespace {

enum class Broke : std::uint8_t { Layout = 1, Window, Size, Stride, Base };

Error refusal(Broke why, infra::ErrorSite site) noexcept {
    return Error{Errc::bad_format, site, std::to_underlying(why)};
}

constexpr std::array<hal::FbLayout, 8> kLayouts{
    hal::FbLayout{hal::FbFormat::Argb8888, hal::ChannelOrder::Rgb},
    hal::FbLayout{hal::FbFormat::Argb8888, hal::ChannelOrder::Bgr},
    hal::FbLayout{hal::FbFormat::Argb1555, hal::ChannelOrder::Rgb},
    hal::FbLayout{hal::FbFormat::Argb1555, hal::ChannelOrder::Bgr},
    hal::FbLayout{hal::FbFormat::Rgb565, hal::ChannelOrder::Rgb},
    hal::FbLayout{hal::FbFormat::Rgb565, hal::ChannelOrder::Bgr},
    hal::FbLayout{hal::FbFormat::Pal8, hal::ChannelOrder::Rgb},
    hal::FbLayout{hal::FbFormat::Pal8, hal::ChannelOrder::Bgr},
};

std::span<const hal::FbLayout> only(hal::FbLayout layout) noexcept {
    const auto at = std::ranges::find(kLayouts, layout);
    return {at, at == kLayouts.end() ? at : at + 1};
}

}

BlockFbScanout::BlockFbScanout(
    hal::ScanoutAskCell& asks,
    const hal::ScanoutLimits& limits,
    const IOutputGeometry& output,
    xthread::WakeRef<SeatTag::Main> main_wake
) noexcept
    : asks_(asks),
      output_(output),
      main_wake_(main_wake.flag()),
      caps_{
          .layouts = only(limits.layout),
          .max_width = limits.max_width,
          .max_height = limits.max_height,
          .stride_grid = limits.stride_grid,
          .base_align = limits.base_align,
          .slot_pitch = limits.slot_pitch,
          .live_writes = limits.live_writes,
          .core_scale = limits.core_scale,
          .fit = limits.fit
      } {}

Ex<void> BlockFbScanout::show(const hal::FbPicture& picture) {
    TASTY_SEAT_BODY(BlockFbScanout);
    if (!caps_.reads(picture.layout))
        return std::unexpected(refusal(Broke::Layout, ERR_SITE()));
    const OutputSize out = output_.output_size();
    const bool fills = caps_.fit == hal::FbFit::FillsOutput
        && !out.empty()
        && picture.window == out.scan_box();
    if (!picture.one_to_one() && !fills)
        return std::unexpected(refusal(Broke::Window, ERR_SITE()));
    if (picture.width == os::ScreenColumns{}
        || picture.height == os::ScreenLines{}
        || picture.width > *caps_.max_width
        || picture.height > *caps_.max_height) {
        return std::unexpected(refusal(Broke::Size, ERR_SITE()));
    }
    if (!picture.stride.on_grid(*caps_.stride_grid) || !picture.line_fits())
        return std::unexpected(refusal(Broke::Stride, ERR_SITE()));
    if (picture.first_pixel.misaligned_to(*caps_.base_align))
        return std::unexpected(refusal(Broke::Base, ERR_SITE()));
    ask_(hal::ScanoutAsk{hal::ScanoutMode::of(picture)});
    return {};
}

Ex<void> BlockFbScanout::show_core() {
    TASTY_SEAT_BODY(BlockFbScanout);
    ask_(hal::ScanoutAsk{});
    return {};
}

void BlockFbScanout::ask_(const hal::ScanoutAsk& ask) noexcept {
    asks_.publish(ask);
    main_wake_.kick();
}

}
