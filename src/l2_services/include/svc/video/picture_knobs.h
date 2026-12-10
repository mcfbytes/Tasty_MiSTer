// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <numbers>
#include <optional>
#include <string_view>

#include "infra/percent.h"
#include "svc/video/hdr_levels.h"

namespace mister::svc::video {

struct HueDegrees {
    std::uint16_t v = 0;
    static const HueDegrees kMax;

    [[nodiscard]] static constexpr std::optional<HueDegrees> of(std::uint32_t deg) noexcept {
        if (deg > kMax.v)
            return std::nullopt;
        return HueDegrees{static_cast<std::uint16_t>(deg)};
    }

    [[nodiscard]] constexpr float radians() const noexcept {
        constexpr float kHalfTurn = 180.0f;
        return static_cast<float>(v) * std::numbers::pi_v<float> / kHalfTurn;
    }

    friend constexpr bool operator==(HueDegrees, HueDegrees) = default;
};

inline constexpr HueDegrees HueDegrees::kMax{360};

struct ChannelGain {
    float gain = 1.0f;
    float offset = 0.0f;
    friend constexpr bool operator==(ChannelGain, ChannelGain) = default;
};

struct GainOffset {
    ChannelGain red{};
    ChannelGain green{};
    ChannelGain blue{};

    [[nodiscard]] static GainOffset parse(std::string_view text) noexcept;
    friend constexpr bool operator==(const GainOffset&, const GainOffset&) = default;
};

struct ColourControls {
    static constexpr infra::Percent kMid = *infra::Percent::of(50);
    infra::Percent brightness = kMid;
    infra::Percent contrast = kMid;
    infra::Percent saturation = infra::Percent::kFull;
    HueDegrees hue{};
    GainOffset gain_offset{};
    friend constexpr bool operator==(const ColourControls&, const ColourControls&) = default;
};

struct PictureKnobs {
    ColourControls colour{};
    HdrLevels hdr_levels{};
    friend constexpr bool operator==(const PictureKnobs&, const PictureKnobs&) = default;
};

}
