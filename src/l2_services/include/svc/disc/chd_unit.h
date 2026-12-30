// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "proto/types.h"
#include "svc/types.h"

namespace mister::svc::disc {

struct ChdUnit {
    std::uint32_t v = 0;
    friend constexpr bool operator==(ChdUnit, ChdUnit) = default;
};

struct ChdUnitInHunk {
    HunkIndex hunk;
    proto::BlockCount ahead;
};

[[nodiscard]] constexpr ChdUnitInHunk split_by(ChdUnit unit, proto::BlockCount per_hunk) noexcept {
    return ChdUnitInHunk{
        .hunk = HunkIndex{unit.v / per_hunk.v},
        .ahead = proto::BlockCount{unit.v % per_hunk.v}
    };
}

}
