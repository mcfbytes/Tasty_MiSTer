// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <optional>
#include <string_view>

#include "cores/minimig/minimig_config.h"
#include "infra/ascii.h"
#include "proto/types.h"

namespace mister::cores::minimig {

inline constexpr proto::IoIndex kHdfSlot0{6};
inline constexpr proto::IoIndex kHdfSlot1{7};
inline constexpr proto::IoIndex kHdfSlot2{8};
inline constexpr proto::IoIndex kHdfSlot3{9};

inline constexpr std::string_view kHardFileExtensions = "HDFVHDIMGDSKISO";

struct HardDisk {
    MinimigConfig::Drive drive;
    proto::IoIndex slot;
    proto::DiskUnit unit;
};

inline constexpr auto kHardDisks = std::to_array<HardDisk>({
    {.drive = MinimigConfig::Drive::Ide0, .slot = kHdfSlot0, .unit = proto::DiskUnit{0}},
    {.drive = MinimigConfig::Drive::Ide1, .slot = kHdfSlot1, .unit = proto::DiskUnit{1}},
    {.drive = MinimigConfig::Drive::Ide2, .slot = kHdfSlot2, .unit = proto::DiskUnit{2}},
    {.drive = MinimigConfig::Drive::Ide3, .slot = kHdfSlot3, .unit = proto::DiskUnit{3}},
});

[[nodiscard]] constexpr bool hard_disk_name(std::string_view path) noexcept {
    return infra::iends_with(path, ".hdf") || infra::iends_with(path, ".vhd");
}

[[nodiscard]] constexpr std::optional<HardDisk> hard_disk_on(proto::IoIndex slot) noexcept {
    for (const HardDisk& disk : kHardDisks)
        if (disk.slot == slot)
            return disk;
    return std::nullopt;
}

}
