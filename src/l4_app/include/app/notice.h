// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "app/event.h"
#include "cores/progress.h"

namespace mister::app {

struct Notice {
    InfoId id = InfoId::None;
    std::optional<cores::Progress> progress{};
};

}
