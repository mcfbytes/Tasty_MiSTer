// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "hal/fb_layout.h"
#include "infra/byte_count.h"
#include "infra/seat.h"
#include "os/screen_types.h"

namespace mister::hal {

enum class LiveWrites : std::uint8_t { Tolerated, Tear };

enum class CoreScale : std::uint8_t { Native, Halved };

enum class FbFit : std::uint8_t { OneToOne, FillsOutput };

enum class GeometryLatch : std::uint8_t { AtFrame, Live };

struct FbScanoutCaps {
    TASTY_SEAT_EXEMPT(const_shared);

    static constexpr infra::ByteCount kPagePitch{4096};

    std::span<const FbLayout> layouts;

    std::optional<os::ScreenColumns> max_width;
    std::optional<os::ScreenLines> max_height;

    std::optional<os::LineBytes> stride_grid;

    std::optional<infra::ByteCount> base_align;

    infra::ByteCount slot_pitch = kPagePitch;

    LiveWrites live_writes = LiveWrites::Tolerated;

    CoreScale core_scale = CoreScale::Native;
    FbFit fit = FbFit::OneToOne;
    GeometryLatch geometry = GeometryLatch::AtFrame;

    [[nodiscard]] static constexpr FbScanoutCaps reading(std::span<const FbLayout> l) noexcept {
        return FbScanoutCaps{
            .layouts = l,
            .max_width = std::nullopt,
            .max_height = std::nullopt,
            .stride_grid = std::nullopt,
            .base_align = std::nullopt,
            .geometry = GeometryLatch::Live
        };
    }

    [[nodiscard]] constexpr bool reads(FbLayout l) const noexcept {
        for (const FbLayout& x : layouts) {
            if (x == l)
                return true;
        }
        return false;
    }

    [[nodiscard]] constexpr bool halves_core_picture() const noexcept {
        return core_scale == CoreScale::Halved && fit == FbFit::FillsOutput;
    }
};

}
