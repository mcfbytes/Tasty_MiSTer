// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "cores/nvram_store.h"
#include "proto/types.h"

namespace mister::cores {

struct HeldSaves {
    proto::ImageTag rows{};
    SavePath pak{};
    friend constexpr bool operator==(const HeldSaves&, const HeldSaves&) = default;
};

}
