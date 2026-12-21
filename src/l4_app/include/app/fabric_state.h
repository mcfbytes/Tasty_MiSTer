// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>
#include <type_traits>

#include "app/types.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "infra/xthread/telemetry.h"
#include "proto/types.h"
#include "os/raw_monotonic_clock.h"

namespace mister::app {

struct FabricState {
    FabricGeneration gen{};
    proto::MemSizeCookie cookie{};
    bool configured = false;
    bool bridges_down = false;
    bool load_ok = false;
};

static_assert(std::is_trivially_copyable_v<FabricState>);
static_assert(std::is_nothrow_default_constructible_v<FabricState>);

using FabricCell = xthread::Telemetry<FabricState, SeatTag::Main>;

inline constexpr std::chrono::nanoseconds kFabricStale = std::chrono::seconds{5};

class FabricStateView {
    TASTY_SEAT_RESIDENT(RT);

public:
    void refresh(const FabricCell& cell, os::RawMonotonicClock::time_point now) noexcept;

    [[nodiscard]] bool configured() const noexcept { return last_.configured && !stale_; }

    [[nodiscard]] bool stale() const noexcept { return stale_; }

    [[nodiscard]] bool unconfigured() const noexcept {
        return last_.bridges_down && !last_.load_ok;
    }

    [[nodiscard]] proto::MemSizeCookie cookie() const noexcept { return last_.cookie; }

    [[nodiscard]] FabricGeneration gen() const noexcept { return last_.gen; }

    [[nodiscard]] const FabricState& value() const noexcept { return last_; }

    [[nodiscard]] infra::Tally expiries() const noexcept { return expiries_; }

    [[nodiscard]] bool ever_fresh() const noexcept { return has_sample_; }

private:
    FabricCell::Reader reader_{};
    FabricState last_{};
    os::RawMonotonicClock::time_point fresh_{};
    infra::Tally expiries_{};
    bool has_sample_ = false;
    bool stale_ = false;
};

}
