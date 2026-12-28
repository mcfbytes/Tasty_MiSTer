// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

#include "infra/decimal_text.h"

namespace mister::cores::tas {

struct MovieRerecordCount {
    std::uint32_t v = 0;

    [[nodiscard]] infra::DecimalText text() const noexcept { return infra::DecimalText{v}; }

    friend constexpr bool operator==(MovieRerecordCount, MovieRerecordCount) = default;
};

[[nodiscard]] std::optional<MovieRerecordCount> rerecord_count(
    std::string_view key,
    std::string_view val
) noexcept;

}
