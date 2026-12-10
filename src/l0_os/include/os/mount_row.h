// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

#include "infra/fixed_str.h"
#include "infra/prelude.h"
#include "infra/seat.h"

namespace mister::os {

enum class MountKind : std::uint8_t { LocalBlock, NetworkShare, Fuse, Virtual };

[[nodiscard]] MountKind mount_kind_of(std::string_view fs_type) noexcept;

struct MountRow {
    TASTY_SEAT_EXEMPT(component);
    static constexpr std::size_t kPathBytes = 64;
    static constexpr std::size_t kTypeBytes = 16;
    FixedStr<kPathBytes, StrFit::Clip> device{};
    FixedStr<kPathBytes, StrFit::Clip> mount_point{};
    FixedStr<kTypeBytes, StrFit::Clip> fs_type{};
    MountKind kind = MountKind::Virtual;
    bool read_only = false;

    [[nodiscard]] bool holds(std::string_view path) const noexcept;
};

}
