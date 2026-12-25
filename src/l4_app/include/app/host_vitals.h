// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <type_traits>

#include "app/status_demand.h"
#include "infra/percent.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/seat_owner_diag.h"
#include "infra/seat_owner_ui.h"
#include "infra/xthread/demand_status.h"
#include "os/card_name.h"
#include "os/host_types.h"
#include "os/mount_row.h"
#include "os/smart_battery.h"
#include "os/time_facts.h"
#include "proto/types.h"

namespace mister::app {

struct SpaceUse {
    TASTY_SEAT_EXEMPT(component);
    proto::FileSize total{};
    proto::FileSize free{};
    friend constexpr bool operator==(SpaceUse, SpaceUse) = default;
};

struct VitalsMount {
    TASTY_SEAT_EXEMPT(component);
    os::MountRow row{};
    std::optional<SpaceUse> space{};
    bool holds_games = false;
};

struct VitalsCard {
    TASTY_SEAT_EXEMPT(component);
    proto::FileSize size{};
    os::CardName name{};
    os::CardMaker maker{};
};

struct HostVitals {
    TASTY_SEAT_EXEMPT(component);
    static constexpr std::size_t kCpus = 4;
    static constexpr std::size_t kMounts = 8;

    std::optional<os::Uptime> uptime{};

    std::array<std::optional<infra::Percent>, kCpus> cpu_load{};
    std::optional<os::CpuKhz> cpu_speed{};
    std::optional<SpaceUse> memory{};

    std::array<std::optional<VitalsMount>, kMounts> mounts{};

    bool usb_drive_mounted = false;
    std::optional<VitalsCard> card{};
    os::TimeFacts time{};

    std::optional<os::SmartBattery> battery{};
};

static_assert(std::is_trivially_copyable_v<HostVitals>);

using HostVitalsChannel = xthread::
    DemandStatus<StatusDemand, seat_owner::Ui, HostVitals, seat_owner::Diag>;
using HostVitalsCell = HostVitalsChannel::StatusCell;

}

namespace mister::infra::xthread {

extern template class DemandViewer<
    app::StatusDemand,
    seat_owner::Ui,
    app::HostVitals,
    seat_owner::Diag>;
extern template class DemandServer<
    app::StatusDemand,
    seat_owner::Ui,
    app::HostVitals,
    seat_owner::Diag>;
}
