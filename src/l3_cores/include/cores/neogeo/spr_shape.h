// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "cores/neogeo/i_rom_shape.h"
#include "cores/types.h"
#include "infra/seat.h"

namespace mister::cores::neogeo {

struct WordCount {
    std::uint32_t v = 0;
    using affine_count = WordCount;

    [[nodiscard]] static constexpr WordCount of(std::span<const std::uint8_t> piece) noexcept {
        return WordCount{static_cast<std::uint32_t>(piece.size() / 2u)};
    }

    [[nodiscard]] constexpr bool holds(std::uint32_t i) const noexcept { return i < v; }

    template <class T>
    [[nodiscard]] std::vector<T> sized_vector() const {
        return std::vector<T>(v);
    }

    friend constexpr bool operator==(WordCount, WordCount) = default;
};

class SprShape final : public IRomShape {
    TASTY_SEAT_RESIDENT(Main);

public:
    void transform(std::span<std::uint8_t> piece) noexcept override;

private:
    std::vector<std::uint16_t> src_;
    std::vector<std::uint16_t> out_;
};

}
