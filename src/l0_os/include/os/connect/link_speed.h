// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <type_traits>

#include "infra/decimal_text.h"
#include "infra/seat.h"

namespace mister::os::connect {

class LinkSpeed {
    TASTY_SEAT_EXEMPT(component);

public:
    constexpr LinkSpeed() noexcept = default;

    [[nodiscard]] static constexpr std::optional<LinkSpeed> of_mbps(std::int32_t mbps) noexcept {
        if (mbps <= 0)
            return std::nullopt;
        return LinkSpeed{static_cast<std::uint32_t>(mbps)};
    }

    [[nodiscard]] infra::DecimalText text() const noexcept { return infra::DecimalText{v}; }

    friend constexpr bool operator==(LinkSpeed, LinkSpeed) = default;

private:
    constexpr explicit LinkSpeed(std::uint32_t mbps) noexcept : v(mbps) {}

    std::uint32_t v = 0;
};

static_assert(std::is_trivially_copyable_v<LinkSpeed>);

}
