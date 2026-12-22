// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "os/types.h"
#include "proto/stage_dest.h"

namespace mister::proto {

struct StageWrite {
    StageDest dest{};
    os::FileSize len{};

    [[nodiscard]] constexpr bool lands() const noexcept { return dest.lands(len); }

    friend constexpr bool operator==(StageWrite, StageWrite) = default;
};

}
