// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <span>

#include "cores/cheat_unit.h"
#include "infra/error.h"
#include "infra/prelude.h"

namespace mister::proto::link {
class CheatFeed;
class Wire;
}

namespace mister::cores {

class ICheatSink {
public:
    virtual ~ICheatSink() = default;

    [[nodiscard]] virtual Ex<void> apply(
        proto::link::Wire& wire,
        std::span<const std::uint8_t> table,
        CheatUnit unit,
        proto::link::CheatFeed& feed
    ) = 0;

protected:
    ICheatSink() = default;
    ICheatSink(const ICheatSink&) = default;
    ICheatSink& operator=(const ICheatSink&) = default;
};

}
