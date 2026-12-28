// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>

#include "app/input/device_roster.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "svc/types.h"

namespace mister::app::input {

class PadLights {
    TASTY_SEAT_RESIDENT(Diag);

public:
    explicit PadLights(const DeviceRosterCell& roster, std::string_view sys_root = "/sys") noexcept
        : cell_(roster),
          sys_root_(sys_root) {}

    PadLights(const PadLights&) = delete;
    PadLights& operator=(const PadLights&) = delete;

    void serve() noexcept;

private:
    struct Shown {
        svc::KeyHash path_hash{};
        std::optional<svc::PlayerIndex> player{};
        friend constexpr bool operator==(const Shown&, const Shown&) = default;
    };

    using ShownPads = std::array<std::optional<Shown>, DeviceRoster::kMaxEntries>;

    void light_(const RosterEntry& e) const noexcept;

    const DeviceRosterCell& cell_;
    DeviceRosterCell::Reader reader_{};
    std::string_view sys_root_;
    DeviceRoster scratch_{};
    ShownPads shown_{};
};

}
