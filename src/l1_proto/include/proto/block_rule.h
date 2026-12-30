// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <span>

#include "proto/block_geometry.h"
#include "proto/lba_window_row.h"
#include "proto/types.h"

namespace mister::proto {

class BlockRule {
public:
    constexpr BlockRule() noexcept = default;

    [[nodiscard]] static constexpr BlockRule fixed(BlockSize size) noexcept {
        return BlockRule{size, {}};
    }

    [[nodiscard]] static constexpr BlockRule windows(std::span<const LbaWindowRow> rows) noexcept {
        return BlockRule{BlockSize{0}, rows};
    }

    [[nodiscard]] constexpr BlockGeometry at(
        SlotIndex slot,
        Lba lba,
        BlockSize wire
    ) const noexcept {
        for (const LbaWindowRow& row : rows_) {
            if (row.holds(slot, lba))
                return row.geometry(wire);
        }
        return BlockGeometry{.block_size = fixed_.empty() ? wire : fixed_};
    }

    friend constexpr bool operator==(const BlockRule& a, const BlockRule& b) noexcept {
        return a.fixed_ == b.fixed_
            && a.rows_.data() == b.rows_.data()
            && a.rows_.size() == b.rows_.size();
    }

private:
    constexpr BlockRule(BlockSize size, std::span<const LbaWindowRow> rows) noexcept
        : fixed_(size),
          rows_(rows) {}

    BlockSize fixed_{0};
    std::span<const LbaWindowRow> rows_{};
};

}
