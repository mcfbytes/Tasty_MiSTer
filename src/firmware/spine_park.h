// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/park_fds.h"

namespace mister::fw {

struct Ground;

struct SpinePark {

    [[nodiscard]] static SpinePark open(Ground& g) noexcept;

    std::optional<xthread::SeatParkFds<SeatTag::Diag>> diag;
    std::optional<xthread::SeatParkFds<SeatTag::Ui>> ui;
    std::optional<xthread::SeatParkFds<SeatTag::Main>> main;
};

}
