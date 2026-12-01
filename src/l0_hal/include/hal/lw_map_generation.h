// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>

#include "infra/decimal_text.h"

namespace mister::hal {

struct LwMapGeneration {
    std::uint16_t v = 0;

    [[nodiscard]] static constexpr std::optional<LwMapGeneration> of(std::uint64_t n) noexcept {
        constexpr std::uint64_t kMax = 0xFFFFu;
        if (n == 0u || n > kMax)
            return std::nullopt;
        return LwMapGeneration{static_cast<std::uint16_t>(n)};
    }

    [[nodiscard]] infra::DecimalText text() const noexcept { return infra::DecimalText{v}; }

    friend constexpr bool operator==(LwMapGeneration, LwMapGeneration) = default;
};

}
