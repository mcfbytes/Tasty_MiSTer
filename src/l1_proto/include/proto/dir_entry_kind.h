// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <ranges>
#include <utility>

#include "hal/reg_word.h"
#include "infra/listed_enum.h"

namespace mister::proto {

enum class DirEntryKind : std::uint32_t {
    Pad = 1,
    Sector = 2,
    Osd = 3,
    Sys = 4,
    Lane = 5,
    Words = 6
};

inline constexpr std::array kDirEntryKinds{
    DirEntryKind::Pad,
    DirEntryKind::Sector,
    DirEntryKind::Osd,
    DirEntryKind::Sys,
    DirEntryKind::Lane,
    DirEntryKind::Words
};
static_assert(
    std::ranges::equal(
        kDirEntryKinds,
        std::views::iota(1u, 1u + kDirEntryKinds.size()),
        {},
        [](DirEntryKind kind) { return std::to_underlying(kind); }
    ),
    "the wire's kind words run from 1 in this order"
);

[[nodiscard]] constexpr bool linked(DirEntryKind kind) noexcept {
    return kind == DirEntryKind::Sector || kind == DirEntryKind::Osd || kind == DirEntryKind::Lane;
}

[[nodiscard]] constexpr std::optional<DirEntryKind> kind_of_wire(hal::RegWord w) noexcept {
    return infra::listed_enum_of(kDirEntryKinds, w);
}

}
