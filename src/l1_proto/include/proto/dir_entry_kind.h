// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <utility>

#include "hal/reg_word.h"

namespace mister::proto {

enum class DirEntryKind : std::uint32_t { Pad = 1, Sector = 2, Osd = 3, Sys = 4, Lane = 5 };
static_assert(std::to_underlying(DirEntryKind::Pad) == 1);
static_assert(std::to_underlying(DirEntryKind::Sector) == 2);
static_assert(std::to_underlying(DirEntryKind::Osd) == 3);
static_assert(std::to_underlying(DirEntryKind::Sys) == 4);
static_assert(std::to_underlying(DirEntryKind::Lane) == 5);

inline constexpr std::array kDirEntryKinds{
    DirEntryKind::Pad,
    DirEntryKind::Sector,
    DirEntryKind::Osd,
    DirEntryKind::Sys,
    DirEntryKind::Lane
};

[[nodiscard]] constexpr bool linked(DirEntryKind kind) noexcept {
    return kind == DirEntryKind::Sector || kind == DirEntryKind::Osd || kind == DirEntryKind::Lane;
}

[[nodiscard]] constexpr std::optional<DirEntryKind> kind_of_wire(hal::RegWord w) noexcept {
    for (const DirEntryKind kind : kDirEntryKinds)
        if (w == hal::RegWord{std::to_underlying(kind)})
            return kind;
    return std::nullopt;
}

}
