// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>

#include "app/mt32_sound.h"

namespace mister::app {

enum class Mt32Command : std::uint8_t {
    Reboot = 0x00,
    Rom = 0x01,
    Font = 0x02,
    Synth = 0x03,
    Stereo = 0x04,
};

struct Mt32SysEx {
    Mt32Command command = Mt32Command::Reboot;
    std::optional<std::byte> operand{};

    [[nodiscard]] static constexpr Mt32SysEx reboot() noexcept { return {}; }

    [[nodiscard]] static constexpr Mt32SysEx select(Mt32Rom rom) noexcept {
        return {.command = Mt32Command::Rom, .operand = operand_of(rom)};
    }

    [[nodiscard]] static constexpr Mt32SysEx select(Mt32SoundFont font) noexcept {
        return {.command = Mt32Command::Font, .operand = font.operand()};
    }

    [[nodiscard]] static constexpr Mt32SysEx select(Mt32Synth synth) noexcept {
        return {.command = Mt32Command::Synth, .operand = operand_of(synth)};
    }

    [[nodiscard]] static constexpr Mt32SysEx reversed_stereo(bool on) noexcept {
        return {.command = Mt32Command::Stereo, .operand = std::byte{on}};
    }

    friend constexpr bool operator==(const Mt32SysEx&, const Mt32SysEx&) = default;
};

}
