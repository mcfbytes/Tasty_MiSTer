// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <compare>
#include <cstddef>
#include <cstdint>

namespace mister::cores {

struct DriveOpcode {
    std::uint8_t v = 0;

    static const DriveOpcode kLast;

    [[nodiscard]] static constexpr std::size_t count() noexcept;

    [[nodiscard]] constexpr DriveOpcode next() const noexcept {
        return DriveOpcode{static_cast<std::uint8_t>(v + 1)};
    }

    friend constexpr auto operator<=>(DriveOpcode, DriveOpcode) = default;
};

inline constexpr DriveOpcode DriveOpcode::kLast{0xF};

constexpr std::size_t DriveOpcode::count() noexcept {
    return std::size_t{kLast.v} + 1;
}

}
