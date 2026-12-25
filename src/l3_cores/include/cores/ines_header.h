// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>

namespace mister::cores {

struct InesHeader {
    std::array<std::byte, 4> magic{};
    std::array<std::byte, 2> bank_counts{};
    std::byte board{};
    std::array<std::byte, 9> rest{};

    [[nodiscard]] constexpr bool battery_cart() const noexcept {
        return magic == kMagic && !board_has_(kTrainer) && board_has_(kBattery);
    }

private:
    static constexpr std::array
        kMagic{std::byte{'N'}, std::byte{'E'}, std::byte{'S'}, std::byte{0x1A}};
    static constexpr std::byte kBattery{0x02};
    static constexpr std::byte kTrainer{0x04};

    [[nodiscard]] constexpr bool board_has_(std::byte flag) const noexcept {
        return (board & flag) != std::byte{};
    }
};

static_assert(sizeof(InesHeader) == 16 && alignof(InesHeader) == 1, "the file's own layout");

}
