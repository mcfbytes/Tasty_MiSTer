// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

#include "cores/cart_save.h"

namespace mister::cores {

struct InesHeader {
    std::array<std::byte, 4> magic{};
    std::array<std::byte, 2> bank_counts{};
    std::byte board{};
    std::array<std::byte, 9> rest{};

    [[nodiscard]] constexpr bool battery_cart() const noexcept {
        return loadable_cart_() && board_has_(kBattery);
    }

    [[nodiscard]] constexpr CartSave save() const noexcept {
        if (battery_cart())
            return CartSave::Battery;
        const bool scratch = loadable_cart_()
            && home_console_()
            && !declares_nvram_()
            && !std::ranges::contains(kOwnSaveMappers, mapper_());
        return scratch ? CartSave::WorkRam : CartSave::Unsaid;
    }

private:
    static constexpr std::array
        kMagic{std::byte{'N'}, std::byte{'E'}, std::byte{'S'}, std::byte{0x1A}};
    static constexpr std::byte kBattery{0x02};
    static constexpr std::byte kTrainer{0x04};

    static constexpr std::array<std::uint16_t, 4> kOwnSaveMappers{16, 99, 111, 159};
    static constexpr std::size_t kRestStart = 7;

    [[nodiscard]] constexpr bool board_has_(std::byte flag) const noexcept {
        return (board & flag) != std::byte{};
    }

    [[nodiscard]] constexpr bool loadable_cart_() const noexcept {
        return magic == kMagic && !board_has_(kTrainer);
    }

    template <std::size_t At>
    [[nodiscard]] constexpr std::uint8_t byte_() const noexcept {
        static_assert(At >= kRestStart && At < kRestStart + 9);
        return std::to_integer<std::uint8_t>(rest[At - kRestStart]);
    }

    [[nodiscard]] constexpr bool nes20_() const noexcept { return (byte_<7>() & 0x0C) == 0x08; }

    [[nodiscard]] constexpr bool home_console_() const noexcept { return (byte_<7>() & 0x03) == 0; }

    [[nodiscard]] constexpr bool declares_nvram_() const noexcept {
        return nes20_() && (byte_<10>() & 0xF0) != 0;
    }

    [[nodiscard]] constexpr bool dirty_() const noexcept {
        return !nes20_()
            && ((byte_<9>() & 0xFE) != 0
                || byte_<10>() != 0
                || byte_<11>() != 0
                || byte_<12>() != 0
                || byte_<13>() != 0
                || byte_<14>() != 0
                || byte_<15>() != 0);
    }

    [[nodiscard]] constexpr std::uint16_t mapper_() const noexcept {
        const unsigned low = std::to_integer<unsigned>(board) >> 4;
        const unsigned high = dirty_() ? 0u : byte_<7>() & 0xF0u;
        const unsigned plane = nes20_() ? (byte_<8>() & 0x0Fu) << 8 : 0u;
        return static_cast<std::uint16_t>(plane | high | low);
    }
};

static_assert(sizeof(InesHeader) == 16 && alignof(InesHeader) == 1, "the file's own layout");

}
