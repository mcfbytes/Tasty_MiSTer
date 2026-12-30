// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <memory>
#include <optional>

#include "infra/error.h"
#include "infra/xthread/wake_flag.h"
#include "infra/prelude.h"
#include "reactor/frame_record.h"
#include "reactor/types.h"
#include "infra/seat.h"
#include "os/clock.h"
#include "os/framebuffer.h"

namespace mister::reactor {

class FrameClock {
    TASTY_SEAT_RESIDENT(Frame);

public:
    struct Wiring {
        const os::IClock& clock;
        FrameCell& cell;
        std::optional<xthread::WakeFlag::Kicker> round_wake{};
    };

    static Ex<std::unique_ptr<FrameClock>> open(const char* fbdev_path, const Wiring& wiring);

    void wait_vsync() noexcept;

private:
    explicit FrameClock(const Wiring& w) noexcept
        : clock_(w.clock),
          cell_(w.cell),
          round_wake_(w.round_wake) {}

    const os::IClock& clock_;

    FrameSeq seq_{};
    FrameCell& cell_;
    os::Framebuffer fb_;
    std::optional<xthread::WakeFlag::Kicker> round_wake_{};
};

}
