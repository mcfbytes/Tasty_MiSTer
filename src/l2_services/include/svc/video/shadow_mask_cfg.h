// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <utility>

#include "infra/fixed_str.h"
#include "svc/video/filter_store.h"

namespace mister::svc::video {

enum class ShadowMaskMode : std::uint8_t { None, X1, X2, X1Rotated, X2Rotated };

[[nodiscard]] constexpr ShadowMaskMode next(ShadowMaskMode m) noexcept {
    return m == ShadowMaskMode::X2Rotated
        ? ShadowMaskMode::None
        : static_cast<ShadowMaskMode>(static_cast<std::uint8_t>(m) + 1);
}

[[nodiscard]] constexpr ShadowMaskMode prev(ShadowMaskMode m) noexcept {
    return m == ShadowMaskMode::None
        ? ShadowMaskMode::X2Rotated
        : static_cast<ShadowMaskMode>(static_cast<std::uint8_t>(m) - 1);
}

[[nodiscard]] constexpr std::byte mode_byte(ShadowMaskMode m) noexcept {
    return static_cast<std::byte>(m);
}

[[nodiscard]] constexpr std::optional<ShadowMaskMode> shadow_mask_mode_of(std::byte b) noexcept {
    if (std::to_integer<std::uint8_t>(b) > std::to_underlying(ShadowMaskMode::X2Rotated))
        return std::nullopt;
    return static_cast<ShadowMaskMode>(b);
}

[[nodiscard]] std::string_view label(ShadowMaskMode m) noexcept;

struct ShadowMaskCfg {
    ShadowMaskMode mode = ShadowMaskMode::None;
    FixedStr<kScalerNameCap, StrFit::Clip> file{};
    friend bool operator==(const ShadowMaskCfg&, const ShadowMaskCfg&) = default;
};

using ShadowMaskCfgBlob = NamedCfgRecord;

[[nodiscard]] ShadowMaskCfgBlob encode_shadow_mask_cfg(const ShadowMaskCfg& cfg) noexcept;

[[nodiscard]] std::optional<ShadowMaskCfg> decode_shadow_mask_cfg(
    std::span<const std::byte> blob
) noexcept;

}
