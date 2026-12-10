// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace mister::svc::video {

inline constexpr std::size_t kFreeSyncSpdBytes = 12;
inline constexpr std::size_t kVesaVrrBytes = 14;

struct VrrPackets {
    std::optional<std::array<std::uint8_t, kFreeSyncSpdBytes>> freesync_spd{};
    std::optional<std::array<std::uint8_t, kVesaVrrBytes>> vesa_spare{};
    friend constexpr bool operator==(const VrrPackets&, const VrrPackets&) = default;
};

}
