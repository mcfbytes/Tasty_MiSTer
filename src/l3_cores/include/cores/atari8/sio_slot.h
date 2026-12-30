// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstdint>
#include <optional>

#include "proto/types.h"

namespace mister::cores::atari8 {

enum class SioSlot : std::uint8_t { D1, D2, D3, D4, HardDisk, Xex, BootD1 };

inline constexpr proto::IoIndex kXexSlot{5};
inline constexpr proto::IoIndex kBootDiskSlot{6};

inline constexpr proto::IoIndex kTapeSlot{7};
inline constexpr proto::IoIndex kBootTapeSlot{8};

[[nodiscard]] constexpr std::optional<SioSlot> sio_slot_of(proto::IoIndex io) noexcept {
    struct Row {
        proto::IoIndex io;
        SioSlot slot;
    };

    constexpr auto kRows = std::to_array<Row>({
        {proto::IoIndex{0}, SioSlot::D1},
        {proto::IoIndex{1}, SioSlot::D2},
        {proto::IoIndex{2}, SioSlot::D3},
        {proto::IoIndex{3}, SioSlot::D4},
        {proto::IoIndex{4}, SioSlot::HardDisk},
        {kXexSlot, SioSlot::Xex},
        {kBootDiskSlot, SioSlot::BootD1},
    });
    for (const Row& row : kRows)
        if (row.io == io)
            return row.slot;
    return std::nullopt;
}

}
