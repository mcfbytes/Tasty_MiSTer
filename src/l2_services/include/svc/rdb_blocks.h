// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "proto/types.h"
#include "svc/disk_geometry.h"

namespace mister::svc {

struct RdbUnit {
    std::uint32_t v = 0;

    [[nodiscard]] static constexpr RdbUnit of(proto::DiskUnit unit) noexcept {
        return RdbUnit{unit.v};
    }

    [[nodiscard]] constexpr std::byte name_digit() const noexcept {
        return static_cast<std::byte>(static_cast<std::uint8_t>(v + std::uint32_t{'0'}));
    }

    friend constexpr bool operator==(RdbUnit, RdbUnit) = default;
};

using RdbSector = std::array<std::byte, DiskGeometry::kSector.block_bytes()>;

[[nodiscard]] RdbSector virtual_rdb_sector(
    const DiskGeometry& drive,
    RdbUnit unit,
    proto::Lba at
) noexcept;

}
