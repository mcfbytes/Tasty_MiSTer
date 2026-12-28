// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <optional>
#include <string_view>
#include <utility>

#include "app/host_vitals.h"
#include "app/status_demand.h"
#include "battery_gauge.h"
#include "hal/transmitter_reach.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/seat_owner_diag.h"
#include "infra/seat_owner_ui.h"
#include "infra/xthread/demand_status.h"
#include "os/cpu_ticks.h"
#include "os/host_probe.h"
#include "os/mount_row.h"
#include "os/raw_monotonic_clock.h"

namespace mister::fw {

class HostVitalsProbe {
    TASTY_SEAT_RESIDENT(Diag);

public:
    static constexpr std::chrono::seconds kPeriod{1};

    HostVitalsProbe(
        app::HostVitalsChannel::Server server,
        std::string_view games_root,
        os::HostProbePaths paths = os::HostProbePaths{},
        std::optional<hal::I2cBusRange> battery_buses = std::nullopt
    ) noexcept
        : server_(std::move(server)),
          games_root_(games_root),
          paths_(paths),
          battery_(battery_buses) {}

    HostVitalsProbe(const HostVitalsProbe&) = delete;
    HostVitalsProbe& operator=(const HostVitalsProbe&) = delete;

    void serve(os::RawMonotonicClock::time_point now) noexcept;

private:
    friend struct HostVitalsProbeTestAccess;

    static constexpr std::size_t kMountRows = 32;

    [[nodiscard]] app::HostVitals sample(app::StatusDemand wanted) noexcept;
    void sample_cpu_load_(app::HostVitals& out) noexcept;
    void sample_mounts_(app::HostVitals& out) noexcept;

    app::HostVitalsChannel::Server server_;
    std::string_view games_root_;
    os::HostProbePaths paths_;
    BatteryGauge battery_;

    std::array<std::optional<os::CpuTicks>, app::HostVitals::kCpus> ticks_{};
    std::optional<os::RawMonotonicClock::time_point> sampled_at_{};

    std::array<os::MountRow, kMountRows> rows_{};
};

}

namespace mister::infra::xthread {

extern template class DemandServer<
    app::StatusDemand,
    seat_owner::Ui,
    app::HostVitals,
    seat_owner::Diag>;
}
