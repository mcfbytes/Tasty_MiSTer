// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <type_traits>

#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"

namespace mister::os::connect {

class Ipv6Addr {
    TASTY_SEAT_EXEMPT(component);

public:
    static constexpr std::size_t kOctets = 16;
    static constexpr std::size_t kMaxTextChars = 39;

    [[nodiscard]] static Ipv6Addr of_octets(std::span<const std::uint8_t, kOctets> octets) noexcept;

    [[nodiscard]] bool is_link_local() const noexcept;

    [[nodiscard]] bool is_private() const noexcept;

    class Text {
    public:
        [[nodiscard]] std::string_view view() const noexcept { return {text_.data()}; }

    private:
        friend class Ipv6Addr;
        std::array<char, kMaxTextChars + 1> text_{};
    };

    [[nodiscard]] Text text() const noexcept;

    friend constexpr bool operator==(const Ipv6Addr&, const Ipv6Addr&) = default;

private:
    std::array<std::uint8_t, kOctets> octets_{};
};

static_assert(std::is_trivially_copyable_v<Ipv6Addr>);
static_assert(sizeof(Ipv6Addr) == Ipv6Addr::kOctets);

}
