// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "app/core_loading.h"

namespace mister::app {

struct LinkCondition {
    bool live = false;
    bool parked = false;
    CoreLoading::Phase loading = CoreLoading::Phase::Off;

    [[nodiscard]] constexpr std::uint8_t diag_byte() const noexcept {
        constexpr std::uint8_t kLiveBit = 1;
        constexpr std::uint8_t kParkedBit = 2;
        constexpr std::uint8_t kStartingBit = 4;
        constexpr std::uint8_t kFeedingBit = 8;
        std::uint8_t byte = 0;
        if (live)
            byte |= kLiveBit;
        if (parked)
            byte |= kParkedBit;
        if (loading == CoreLoading::Phase::Starting)
            byte |= kStartingBit;
        if (loading == CoreLoading::Phase::Feeding)
            byte |= kFeedingBit;
        return byte;
    }

    friend constexpr bool operator==(const LinkCondition&, const LinkCondition&) = default;
};

static_assert(LinkCondition{}.diag_byte() == 0, "no fact, no bit");
static_assert(
    LinkCondition{.live = true, .loading = CoreLoading::Phase::Starting}.diag_byte() == 5,
    "live is bit 0, starting bit 2"
);
static_assert(
    LinkCondition{.live = true, .loading = CoreLoading::Phase::Feeding}.diag_byte() == 9,
    "feeding is bit 3"
);

}
