// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <compare>
#include <cstdint>
#include <optional>
#include <string_view>

namespace mister::svc {

struct ReleaseDate {
    std::uint32_t v = 0;

    [[nodiscard]] static std::optional<ReleaseDate> of_digits(std::string_view digits) noexcept;
    friend constexpr auto operator<=>(ReleaseDate, ReleaseDate) = default;
};

struct BootcoreCandidate {
    bool exact = false;
    ReleaseDate date{};

    [[nodiscard]] constexpr bool beats(const BootcoreCandidate& best) const noexcept {
        return exact || (!best.exact && date > best.date);
    }
};

}
