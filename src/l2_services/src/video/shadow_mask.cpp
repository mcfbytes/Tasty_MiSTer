// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/video/shadow_mask.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <optional>
#include <string_view>

#include "infra/ascii.h"
#include "infra/stock_scan.h"
#include "svc/text_lines.h"

namespace mister::svc::video {

namespace {
constexpr hal::LinkWord kFlagEnabled{1u << 3};
constexpr hal::LinkWord kFlagRotated{1u << 2};
constexpr hal::LinkWord kFlag2x{1u << 1};
constexpr hal::LinkWord kTagVmax{1u << 13};
constexpr hal::LinkWord kTagHmax{2u << 13};
constexpr hal::LinkWord kTagLut{3u << 13};
constexpr hal::LinkWord kLutV2Body{0x7FF};
constexpr hal::LinkWord kLutV1Cell{7};
constexpr hal::LinkWord kLutV1Fixed{0x2A};
constexpr std::string_view kResolutionKey = "resolution=";

struct ScannedCell {
    unsigned v = 0;

    [[nodiscard]] hal::LinkWord lut_word(bool v2) const noexcept {
        const hal::LinkWord cell{static_cast<std::uint16_t>(v)};
        return kTagLut.with(
            v2 ? cell.masked(kLutV2Body) : kLutV1Fixed.with_high_byte_of(cell.masked(kLutV1Cell))
        );
    }
};

struct ScannedDim {
    int v = 0;

    [[nodiscard]] hal::LinkWord last_under(hal::LinkWord tag) const noexcept {
        return tag.with(hal::LinkWord{static_cast<std::uint16_t>(v - 1)});
    }
};

struct ScannedLines {
    unsigned v = 0;

    [[nodiscard]] bool reached_by(OutputLines height) const noexcept {
        return v <= std::numeric_limits<std::uint16_t>::max()
            && height.at_least(OutputLines{static_cast<std::uint16_t>(v)});
    }
};

using MaskSize = std::array<int, 2>;
}

hal::LinkWord shadow_mask_flag(ShadowMaskMode m) noexcept {
    switch (m) {
        case ShadowMaskMode::None:
            return hal::LinkWord{};
        case ShadowMaskMode::X1:
            return kFlagEnabled;
        case ShadowMaskMode::X2:
            return kFlagEnabled.with(kFlag2x);
        case ShadowMaskMode::X1Rotated:
            return kFlagEnabled.with(kFlagRotated);
        case ShadowMaskMode::X2Rotated:
            return kFlagEnabled.with(kFlagRotated).with(kFlag2x);
    }
    return hal::LinkWord{};
}

std::optional<ShadowMaskImage> parse_shadow_mask(std::string_view text, OutputLines height) {

    std::string_view start = text;
    {
        TextLines cursor{text};
        std::array<std::uint32_t, 1> res{};
        while (const std::optional<std::string_view> line = cursor.next()) {
            if (!infra::istarts_with(*line, kResolutionKey))
                continue;

            const std::string_view value = line->substr(kResolutionKey.size());
            if (infra::stock_scan::scan_u32s(value, ' ', res) == 0
                && !std::ranges::all_of(value, infra::ascii_space))
                continue;
            if (ScannedLines{res[0]}.reached_by(height))
                start = cursor.rest();
        }
    }

    ShadowMaskImage image{};
    TextLines cursor{start};
    MaskSize size{-1, -1};
    auto& [w, h] = size;
    int y = 0;
    bool v2 = false;
    bool loaded = false;
    while (const std::optional<std::string_view> line = cursor.next()) {
        if (w == -1) {
            if (infra::ieq(*line, "v2")) {
                v2 = true;
                continue;
            }
            if (infra::istarts_with(*line, kResolutionKey))
                continue;
            const std::size_t n = infra::stock_scan::scan_i32s(*line, ',', size);
            constexpr auto kMaxDim = std::ssize(ShadowMaskRow{});
            if (n != size.size() || w <= 0 || h <= 0 || w > kMaxDim || h > kMaxDim)
                return std::nullopt;
        } else {

            ShadowMaskRow p{};
            const std::size_t cells = infra::stock_scan::scan_hex32s(*line, ',', p);
            if (cells != static_cast<std::size_t>(w))
                return std::nullopt;
            for (const unsigned cell : p)
                image.storage.push_back(ScannedCell{cell}.lut_word(v2));
            y += 1;
            if (y == h) {
                loaded = true;
                break;
            }
        }
    }
    if (!loaded)
        return std::nullopt;
    image.storage.push_back(ScannedDim{w}.last_under(kTagHmax));
    image.storage.push_back(ScannedDim{h}.last_under(kTagVmax));
    return image;
}

}
