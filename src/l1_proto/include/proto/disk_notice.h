// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "infra/index_set.h"
#include "infra/message_sum.h"

namespace mister::proto {

enum class DiskNotice : std::uint8_t {

    Reset,

    OsdShown,

    Leaving,

    Restarting,

    Started,
    kCount,
};

using DiskNotices = infra::IndexSet<DiskNotice, infra::ordinal(DiskNotice::kCount), std::uint8_t>;

}
