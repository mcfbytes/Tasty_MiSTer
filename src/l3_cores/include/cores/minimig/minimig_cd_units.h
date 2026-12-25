// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <optional>
#include <string_view>

#include "cores/minimig/minimig_config.h"
#include "proto/types.h"

namespace mister::cores::minimig {

inline constexpr proto::IoIndex kCd32Slot{10};
inline constexpr proto::IoIndex kCdtvSlot{11};

inline constexpr std::string_view kDiscExtensions = "ISOCUECHDIMG";

struct CdDriveRow {
    MinimigConfig::Drive drive;
    proto::IoIndex slot;
    proto::DiskUnit unit;
};

inline constexpr auto kCdDrives = std::to_array<CdDriveRow>({
    {.drive = MinimigConfig::Drive::Cd32, .slot = kCd32Slot, .unit = proto::DiskUnit{0}},
    {.drive = MinimigConfig::Drive::Cdtv, .slot = kCdtvSlot, .unit = proto::DiskUnit{1}},
});

[[nodiscard]] constexpr std::optional<CdDriveRow> cd_drive_on(proto::IoIndex slot) noexcept {
    for (const CdDriveRow& drive : kCdDrives)
        if (drive.slot == slot)
            return drive;
    return std::nullopt;
}

[[nodiscard]] constexpr std::optional<CdDriveRow> cd_drive_of(
    MinimigConfig::Drive record
) noexcept {
    for (const CdDriveRow& drive : kCdDrives)
        if (drive.drive == record)
            return drive;
    return std::nullopt;
}

}
