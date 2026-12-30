// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <span>

#include "proto/block_geometry.h"
#include "proto/types.h"
#include "proto/window_shape.h"

namespace mister::proto {

struct LbaWindowRow {
    SlotIndex slot{};
    Lba first{};
    BlockCount blocks{};
    BlockSize block_size{0};
    WindowShape shape = WindowShape::Data;
    WindowPolicy policy = WindowPolicy::Image;

    [[nodiscard]] constexpr Lba end() const noexcept { return first + blocks; }

    [[nodiscard]] constexpr bool holds(SlotIndex at, Lba lba) const noexcept {
        return at == slot && first <= lba && lba < end();
    }

    [[nodiscard]] constexpr BlockSize served_size(BlockSize wire) const noexcept {
        return block_size.empty() ? wire : block_size;
    }

    [[nodiscard]] constexpr BlockGeometry geometry(BlockSize wire) const noexcept {
        return BlockGeometry{.block_size = served_size(wire), .policy = policy};
    }

    [[nodiscard]] constexpr FileOffset first_byte() const noexcept {
        return served_size(BlockSize{kDefaultBlockBytes}).position_of(first);
    }

    [[nodiscard]] constexpr FileOffset end_byte() const noexcept {
        return served_size(BlockSize{kDefaultBlockBytes}).position_of(end());
    }

    [[nodiscard]] constexpr bool holds_byte(FileOffset at) const noexcept {
        return first_byte() <= at && at < end_byte();
    }
};

[[nodiscard]] constexpr bool lba_windows_joined(std::span<const LbaWindowRow> rows) noexcept {
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const LbaWindowRow& row = rows[i];
        if (row.blocks == BlockCount{} || row.end() <= row.first)
            return false;
        const bool data = row.shape == WindowShape::Data;
        if (data != (row.policy == WindowPolicy::Image))
            return false;
        if (data && (row.first != Lba{} || !row.block_size.empty()))
            return false;
        const BlockSize size = row.served_size(BlockSize{kDefaultBlockBytes});
        if (size > BlockSize{kBlockStagingBytes})
            return false;
        for (std::size_t j = i + 1; j < rows.size(); ++j) {
            const LbaWindowRow& later = rows[j];
            if (later.slot != row.slot)
                continue;
            if (later.first < row.end())
                return false;
            const bool apart = later.first_byte() >= row.end_byte()
                || later.end_byte() <= row.first_byte();
            if (!apart)
                return false;
        }
    }
    return true;
}

}
