// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>

namespace mister::svc {

struct BootcoreDelay {
    std::chrono::seconds v{};

    [[nodiscard]] static constexpr BootcoreDelay of(std::int32_t ini) noexcept {
        return BootcoreDelay{std::chrono::seconds{ini > 0 ? ini : 0}};
    }

    [[nodiscard]] constexpr bool immediate() const noexcept { return v == std::chrono::seconds{}; }

    template <class Instant>
    [[nodiscard]] constexpr auto after(Instant start) const noexcept {
        return start + v;
    }

    [[nodiscard]] constexpr std::chrono::seconds length() const noexcept { return v; }

    friend constexpr bool operator==(BootcoreDelay, BootcoreDelay) = default;
};

}
