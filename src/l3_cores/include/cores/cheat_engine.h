// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

namespace mister::proto::link {
class Wire;
}

namespace mister::cores {

enum class CheatNotice : std::uint8_t {
    None,
    BadCode,
    NoEngine,
};

class ICheatEngine {
public:
    virtual ~ICheatEngine() = default;

    virtual void service_cheat_tick(proto::link::Wire& wire) noexcept = 0;

    [[nodiscard]] virtual CheatNotice take_notice() noexcept = 0;

protected:
    ICheatEngine() = default;
    ICheatEngine(const ICheatEngine&) = default;
    ICheatEngine& operator=(const ICheatEngine&) = default;
};

}
