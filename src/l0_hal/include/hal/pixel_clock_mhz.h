// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <limits>
#include <optional>

namespace mister::hal {

class PixelClockMhz {
public:
    [[nodiscard]] static constexpr std::optional<PixelClockMhz> of(double mhz) noexcept {
        if (!(mhz > 0.0) || !(mhz <= std::numeric_limits<double>::max()))
            return std::nullopt;
        return PixelClockMhz{mhz};
    }

    [[nodiscard]] constexpr double mhz() const noexcept { return mhz_; }

    friend constexpr bool operator==(PixelClockMhz, PixelClockMhz) = default;

private:
    constexpr explicit PixelClockMhz(double mhz) noexcept : mhz_(mhz) {}

    double mhz_;
};

}
