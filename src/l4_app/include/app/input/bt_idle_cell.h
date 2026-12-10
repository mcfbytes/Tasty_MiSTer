// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <optional>

#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/telemetry.h"
#include "os/connect/bt_addr.h"

namespace mister::app::input {

struct BtIdleAsk {
    static constexpr std::size_t kMax = 8;
    std::array<std::optional<os::connect::BtAddr>, kMax> addrs{};
};

using BtIdleCell = xthread::Telemetry<BtIdleAsk, SeatTag::Input>;

}
