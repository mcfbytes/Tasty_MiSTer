// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>

#include "infra/opt_ref.h"
#include "os/delay.h"

namespace mister::app {

enum class ExitReboot : std::uint8_t { None, Cold };

class IBoardReset {
public:
    virtual ~IBoardReset() = default;
    virtual void board_reset() = 0;

protected:
    IBoardReset() = default;
    IBoardReset(const IBoardReset&) = default;
    IBoardReset& operator=(const IBoardReset&) = default;
};

using ISleeper = os::IDelay;

void sleep_ms(infra::OptRef<ISleeper> sleeper, std::chrono::milliseconds ms) noexcept;

class IStopSignal {
public:
    virtual ~IStopSignal() = default;
    virtual bool stop_requested() const = 0;

protected:
    IStopSignal() = default;
    IStopSignal(const IStopSignal&) = default;
    IStopSignal& operator=(const IStopSignal&) = default;
};

struct BoardOps {
    infra::OptRef<IBoardReset> reset{};
    infra::OptRef<ISleeper> sleeper{};
    infra::OptRef<IStopSignal> stop{};
};

}
