// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "infra/byte_count.h"

namespace mister::hal {

enum class FbFormat : std::uint8_t { Argb8888, Argb1555, Rgb565, Pal8 };

enum class ChannelOrder : std::uint8_t { Rgb, Bgr };

struct FbLayout {
    FbFormat format = FbFormat::Rgb565;
    ChannelOrder order = ChannelOrder::Rgb;

    [[nodiscard]] static constexpr FbLayout of(FbFormat f, ChannelOrder o) noexcept {
        return FbLayout{f, f == FbFormat::Pal8 ? ChannelOrder::Rgb : o};
    }

    [[nodiscard]] constexpr infra::ByteCount pixel_bytes() const noexcept {
        constexpr infra::ByteCount kWord{4}, kHalf{2}, kByte{1};
        switch (format) {
            case FbFormat::Argb8888:
                return kWord;
            case FbFormat::Argb1555:
            case FbFormat::Rgb565:
                return kHalf;
            case FbFormat::Pal8:
                return kByte;
        }
        return infra::ByteCount{};
    }

    friend constexpr bool operator==(FbLayout, FbLayout) = default;
};

}
