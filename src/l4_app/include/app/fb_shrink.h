// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "app/picture_size.h"

namespace mister::app {

inline constexpr PictureSize kFbAutoFrame{PicturePixels::of(1920), PictureRows::of(1080)};

struct FbShrink {
    enum class Kind : std::uint8_t { Auto, Half, Quarter };
    Kind v = Kind::Auto;

    [[nodiscard]] static constexpr FbShrink of_ini(std::uint8_t fb_size) noexcept {
        constexpr std::uint8_t kAutoMax = 1;
        constexpr std::uint8_t kHalfMax = 3;
        if (fb_size <= kAutoMax)
            return FbShrink{Kind::Auto};
        return FbShrink{fb_size <= kHalfMax ? Kind::Half : Kind::Quarter};
    }

    [[nodiscard]] constexpr PictureSize of(PictureSize out) const noexcept {
        constexpr std::uint8_t kQuarterDivisor = 4;
        switch (v) {
            case Kind::Auto:
                return out.halved_if(!out.fits_scaler_frame(kFbAutoFrame));
            case Kind::Half:
                return out.halved();
            case Kind::Quarter:
                break;
        }
        return PictureSize{
            out.width.divided_by(kQuarterDivisor),
            out.rows.divided_by(kQuarterDivisor)
        };
    }

    friend constexpr bool operator==(FbShrink, FbShrink) = default;
};

}
