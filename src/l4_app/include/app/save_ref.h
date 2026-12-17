// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/path_text.h"
#include "proto/types.h"

namespace mister::app {

struct SaveRef {
    PathText path{};
    proto::FileSize bytes{};

    [[nodiscard]] bool any() const noexcept { return !path.empty(); }
};

}
