// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "ui/types.h"

namespace mister::ui {

struct SheetMove {
    std::optional<RowIndex> open{};
    bool close = false;
};

}
