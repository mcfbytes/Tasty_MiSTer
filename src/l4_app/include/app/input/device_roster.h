// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <span>

#include "app/input/roster_entry.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/telemetry.h"
#include "svc/input/engine_types.h"
#include "svc/types.h"

namespace mister::app::input {

struct DeviceRoster {
    static constexpr std::size_t kMaxEntries = svc::DeviceSlot::kCount;
    std::array<std::optional<RosterEntry>, kMaxEntries> entries{};

    svc::input::KbdEmu kbd_emu = svc::input::KbdEmu::Off;

    [[nodiscard]] infra::OptRef<const RosterEntry> find(svc::KeyHash key) const noexcept;

    [[nodiscard]] infra::OptRef<const RosterEntry> holding(svc::PlayerIndex player) const noexcept;

    [[nodiscard]] std::span<const std::optional<RosterEntry>> listed() const noexcept;
};

using DeviceRosterCell = xthread::Telemetry<DeviceRoster, SeatTag::Input>;

}
