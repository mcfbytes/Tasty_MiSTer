// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstdint>

#include "hal/types.h"
#include "proto/rotation_dir.h"

namespace mister::proto {

enum class OsdRotation : std::uint8_t { None = 0, Left = 1, Right = 3 };

enum class OsdRotate : std::uint8_t { None = 0, Right = 1, Left = 2, MatchGame = 3 };

[[nodiscard]] constexpr OsdRotate osd_rotate_of_ini(std::uint8_t byte) noexcept {
    switch (byte) {
        case 1:
            return OsdRotate::Right;
        case 2:
            return OsdRotate::Left;
        case 3:
            return OsdRotate::MatchGame;
        default:
            return OsdRotate::None;
    }
}

struct OsdRotations {
    OsdRotation hdmi = OsdRotation::None;
    OsdRotation vga = OsdRotation::None;

    [[nodiscard]] static constexpr OsdRotations both(OsdRotation r) noexcept { return {r, r}; }

    friend constexpr bool operator==(OsdRotations, OsdRotations) = default;
};

[[nodiscard]] constexpr OsdRotation osd_rotation_of_game(RotationDir game) noexcept {
    switch (game) {
        case RotationDir::Cw:
            return OsdRotation::Right;
        case RotationDir::Ccw:
            return OsdRotation::Left;
        case RotationDir::None:
            break;
    }
    return OsdRotation::None;
}

[[nodiscard]] constexpr OsdRotations osd_rotations_for(
    OsdRotate rotate,
    RotationDir game
) noexcept {
    switch (rotate) {
        case OsdRotate::Right:
            return OsdRotations::both(OsdRotation::Right);
        case OsdRotate::Left:
            return OsdRotations::both(OsdRotation::Left);
        case OsdRotate::MatchGame:
            return OsdRotations{.hdmi = OsdRotation::None, .vga = osd_rotation_of_game(game)};
        case OsdRotate::None:
            break;
    }
    return OsdRotations{};
}

[[nodiscard]] constexpr std::array<hal::LinkWord, 1> rotation_words(OsdRotation rotate) noexcept {
    return {hal::LinkWord{static_cast<std::uint16_t>(rotate)}};
}

}
