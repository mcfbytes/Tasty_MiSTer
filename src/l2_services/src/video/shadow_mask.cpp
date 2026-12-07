// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/video/shadow_mask.h"

#include <cstddef>
#include <cstdio>
#include <iterator>
#include <limits>
#include <string_view>
#include <utility>

#include "infra/ascii.h"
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

std::optional<ShadowMaskImage> parse_shadow_mask(std::span<char> text, OutputLines height) {
    if (text.empty())
        return std::nullopt;
    char* const end = text.data() + text.size() - 1;

    char* start = text.data();
    {
        TextLines cursor{text.data(), end};
        unsigned res = 0;
        while (const char* line = cursor.next()) {
            if (!infra::istarts_with(line, kResolutionKey))
                continue;
            if (std::sscanf(line + kResolutionKey.size(), "%u", &res) == 0)
                continue;
            if (ScannedLines{res}.reached_by(height))
                start = cursor.pos;
        }
    }

    ShadowMaskImage image{};
    TextLines cursor{start, end};
    MaskSize size{-1, -1};
    auto& [w, h] = size;
    int y = 0;
    bool v2 = false;
    bool loaded = false;
    while (const char* line = cursor.next()) {
        if (w == -1) {
            if (infra::ieq(line, "v2")) {
                v2 = true;
                continue;
            }
            if (infra::istarts_with(line, kResolutionKey))
                continue;
            const int n = std::sscanf(line, "%d,%d", &w, &h);
            constexpr auto kMaxDim = std::ssize(ShadowMaskRow{});
            if (n != std::ssize(size) || w <= 0 || h <= 0 || w > kMaxDim || h > kMaxDim)
                return std::nullopt;
        } else {

            ShadowMaskRow p{};
            const bool whole = [&]<std::size_t... I>(std::index_sequence<I...>) {
                return std::sscanf(
                           line,
                           "%X,%x,%x,%x,%x,%x,%x,%x,%x,%x,%x,%x,%x,%x,%x,%x",
                           &p[I]...
                       )
                    == w;
            }(std::make_index_sequence<std::tuple_size_v<ShadowMaskRow>>{});
            if (!whole)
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
