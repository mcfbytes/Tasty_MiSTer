// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "proto/types.h"

namespace mister::cores::tas {

inline constexpr proto::BlockSize kCopierGrid{1024};
inline constexpr proto::FileSize kCopierHeader{512};
inline constexpr proto::FileSize kSmdHeader{128};

[[nodiscard]] constexpr proto::FileSize tail_remainder(
    proto::FileSize size,
    proto::BlockSize grid
) noexcept {
    return size - grid.bytes_of(grid.blocks_in(size));
}

[[nodiscard]] constexpr proto::FileSize copier_header(proto::FileSize size) noexcept {
    const proto::FileSize rest = tail_remainder(size, kCopierGrid);
    if (rest == kCopierHeader || rest == kSmdHeader)
        return rest;
    return {};
}

}
