// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <type_traits>

#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/telemetry.h"

namespace mister::app {

class StatusDemand {
    TASTY_SEAT_EXEMPT(component);

public:
    constexpr StatusDemand() noexcept = default;

    [[nodiscard]] static constexpr StatusDemand vitals() noexcept {
        StatusDemand out;
        out.vitals_ = true;
        return out;
    }

    [[nodiscard]] constexpr StatusDemand merged_with(StatusDemand other) const noexcept {
        StatusDemand out = *this;
        out.vitals_ = vitals_ || other.vitals_;
        return out;
    }

    [[nodiscard]] constexpr bool wants_vitals() const noexcept { return vitals_; }

    friend constexpr bool operator==(StatusDemand, StatusDemand) = default;

private:
    bool vitals_ = false;
};

static_assert(std::is_trivially_copyable_v<StatusDemand>);

using StatusDemandCell = xthread::Telemetry<StatusDemand, SeatTag::Ui>;

}
