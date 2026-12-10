// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <type_traits>

#include "infra/decimal_text.h"
#include "infra/seat.h"

namespace mister::os::connect {

class PrefixLen {
    TASTY_SEAT_EXEMPT(component);

public:
    constexpr PrefixLen() noexcept = default;

    [[nodiscard]] static constexpr std::optional<PrefixLen> of(std::uint8_t bits) noexcept {
        constexpr std::uint8_t kMaxV6 = 128;
        if (bits > kMaxV6)
            return std::nullopt;
        return PrefixLen{bits};
    }

    [[nodiscard]] static std::optional<PrefixLen> of_netmask(
        std::uint32_t mask_host_order
    ) noexcept;

    [[nodiscard]] infra::DecimalText text() const noexcept { return infra::DecimalText{v}; }

    friend constexpr bool operator==(PrefixLen, PrefixLen) = default;

private:
    constexpr explicit PrefixLen(std::uint8_t bits) noexcept : v(bits) {}

    std::uint8_t v = 0;
};

static_assert(std::is_trivially_copyable_v<PrefixLen>);
static_assert(sizeof(PrefixLen) == 1);

}
