// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "hal/types.h"
#include "infra/prelude.h"
#include "svc/video/shadow_mask_cfg.h"

namespace mister::svc::video {

[[nodiscard]] hal::LinkWord shadow_mask_flag(ShadowMaskMode m) noexcept;

struct OutputLines {
    std::uint16_t v = 0;

    [[nodiscard]] constexpr bool at_least(OutputLines floor) const noexcept { return v >= floor.v; }

    friend constexpr bool operator==(OutputLines, OutputLines) = default;
};

using ShadowMaskRow = std::array<unsigned, 16>;

struct ShadowMaskImage {
    std::vector<hal::LinkWord> storage{};

    [[nodiscard]] std::span<const hal::LinkWord> words() const noexcept { return storage; }
};

[[nodiscard]] std::optional<ShadowMaskImage> parse_shadow_mask(
    std::string_view text,
    OutputLines height
);

}
