// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "hal/types.h"
#include "infra/affine.h"
#include "infra/fixed_str.h"
#include "infra/prelude.h"
#include "svc/video/filter_store.h"

namespace mister::svc::video {

using infra::affine::operator+;

struct GammaCfg {
    bool enabled = false;
    FixedStr<kScalerNameCap, StrFit::Clip> curve{};
    friend bool operator==(const GammaCfg&, const GammaCfg&) = default;
};

using GammaCfgBlob = NamedCfgRecord;

[[nodiscard]] GammaCfgBlob encode_gamma_cfg(const GammaCfg& cfg) noexcept;

[[nodiscard]] std::optional<GammaCfg> decode_gamma_cfg(std::span<const std::byte> blob) noexcept;

using GammaEntryLevels = std::array<int, 3>;

struct GammaEntryCount {
    std::uint16_t v = 0;
    using affine_count = GammaEntryCount;

    [[nodiscard]] constexpr hal::LinkWord word(std::byte level) const noexcept {
        return hal::LinkWord::of_byte(level).with_high_byte(static_cast<std::uint8_t>(v));
    }

    [[nodiscard]] constexpr GammaEntryCount next() const noexcept {
        return *this + GammaEntryCount{1};
    }

    friend constexpr bool operator==(GammaEntryCount, GammaEntryCount) = default;
};

inline constexpr GammaEntryCount kGammaMaxEntries{256};

struct GammaCurve {
    std::vector<hal::LinkWord> storage{};
    GammaEntryCount entries{};

    [[nodiscard]] std::span<const hal::LinkWord> words() const noexcept { return storage; }
};

[[nodiscard]] GammaCurve parse_gamma_curve(std::string_view text);

}
