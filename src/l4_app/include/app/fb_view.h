// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string>

#include "app/picture_size.h"
#include "app/row_bytes.h"
#include "hal/fb_layout.h"
#include "hal/fpga_memory.h"

namespace mister::app {

inline constexpr std::uint32_t kFramebufferPageBytes = hal::kFramebufferHeader.bytes();

inline constexpr std::uint32_t kFramebufferSlotAlign = 4096;

struct FbView {
    std::uint32_t offset = 0;

    PictureSize size{};
    RowBytes stride{};

    hal::FbLayout layout = hal::FbLayout::of(hal::FbFormat::Rgb565, hal::ChannelOrder::Rgb);

    [[nodiscard]] static constexpr FbView of(
        PictureSize size,
        RowBytes stride,
        hal::FbLayout layout
    ) noexcept {
        return FbView{kFramebufferPageBytes, size, stride, layout};
    }

    [[nodiscard]] std::string mode_line() const {
        std::string line;
        switch (layout.format) {
            case hal::FbFormat::Argb8888:
                line = "8888";
                break;
            case hal::FbFormat::Argb1555:
                line = "1555";
                break;
            case hal::FbFormat::Rgb565:
                line = "565";
                break;
            case hal::FbFormat::Pal8:
                line = "8";
                break;
        }
        line += layout.order == hal::ChannelOrder::Bgr ? " 1 " : " 0 ";
        line += size.pixels().text().view();
        line += ' ';
        line += size.lines().text().view();
        line += ' ';
        line += stride.text().view();
        line += '\n';
        return line;
    }
};

}
