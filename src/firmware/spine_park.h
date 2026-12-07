// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "infra/prelude.h"
#include "infra/xthread/park_fds.h"

namespace mister::fw {

struct Ground;

struct SpinePark {

    [[nodiscard]] static SpinePark open(Ground& g) noexcept;

    std::optional<xthread::ParkFds> diag;
    std::optional<xthread::ParkFds> ui;
    std::optional<xthread::ParkFds> main;
};

}
