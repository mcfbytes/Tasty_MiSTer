// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

#include "app/picture_pixels.h"
#include "app/picture_row.h"
#include "app/picture_size.h"
#include "svc/config_snapshot.h"
#include "svc/types.h"

namespace mister::app {

class CrtConsole {
public:
    [[nodiscard]] static constexpr std::optional<CrtConsole> of(
        const svc::ConfigSnapshot& cfg
    ) noexcept {
        if (!cfg.fb_terminal_crt()
            || cfg.vga_scaler()
            || svc::direct_video_resolved(cfg) != svc::DirectVideo::Off)
            return std::nullopt;
        constexpr std::uint16_t kNtscRows = 240, kPalRows = 288, kDoubled = 2;
        const std::uint16_t rows = cfg.menu_pal() ? kPalRows : kNtscRows;
        return CrtConsole{PictureRows::of(cfg.forced_scandoubler() ? rows * kDoubled : rows)};
    }

    [[nodiscard]] constexpr PictureSize size() const noexcept {
        constexpr std::uint16_t kColumns = 640;
        return PictureSize{PicturePixels::of(kColumns), rows_};
    }

    [[nodiscard]] constexpr std::string_view font() const noexcept {
        constexpr PictureRows kTallFontRows{400};
        return rows_ >= kTallFontRows ? "lat1-16" : "lat1-08";
    }

    friend constexpr bool operator==(CrtConsole, CrtConsole) = default;

private:
    constexpr explicit CrtConsole(PictureRows rows) noexcept : rows_(rows) {}

    PictureRows rows_;
};

}
