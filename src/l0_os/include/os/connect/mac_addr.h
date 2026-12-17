// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <type_traits>

#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "os/connect/hex_digit.h"

namespace mister::os::connect {

class MacAddr {
    TASTY_SEAT_EXEMPT(component);

public:
    static constexpr std::size_t kOctets = 6;
    static constexpr std::size_t kTextChars = kSixOctetChars;

    [[nodiscard]] static Ex<MacAddr> parse(std::string_view text) noexcept;

    class Text {
    public:
        [[nodiscard]] std::string_view view() const noexcept { return {text_.data(), kTextChars}; }

    private:
        friend class MacAddr;
        std::array<char, kTextChars + 1> text_{};
    };

    [[nodiscard]] Text text() const noexcept;

    friend constexpr bool operator==(const MacAddr&, const MacAddr&) = default;

private:
    SixOctets octets_{};
};

static_assert(std::is_trivially_copyable_v<MacAddr>);
static_assert(sizeof(MacAddr) == MacAddr::kOctets);

}
