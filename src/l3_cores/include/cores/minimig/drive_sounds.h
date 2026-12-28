// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "hal/fabric_region.h"

namespace mister::cores::minimig {

inline constexpr std::size_t kDriveSoundCount = 16;
inline constexpr std::size_t kDriveSoundSlot = 0x40000;
inline constexpr std::uint32_t kDriveSoundBytes = kDriveSoundCount * kDriveSoundSlot;

inline constexpr hal::FabricRegion kDriveSoundsRegion{
    hal::FabricBytes{0x0780'0000u},
    kDriveSoundBytes,
    "minimig-drivesounds"
};

inline constexpr std::size_t kDriveSoundFileMost = kDriveSoundCount * kDriveSoundSlot + 0x1000;

struct DriveSoundPiece {
    std::size_t at = 0;
    std::vector<std::byte> bytes;

    void append(std::uint16_t word);
};

[[nodiscard]] std::vector<DriveSoundPiece> drive_sound_pieces(std::span<const std::byte> file);

}
