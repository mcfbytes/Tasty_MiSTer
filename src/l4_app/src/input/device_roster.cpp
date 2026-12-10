// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/input/device_roster.h"

#include <algorithm>

namespace mister::app::input {

infra::OptRef<const RosterEntry> DeviceRoster::find(svc::KeyHash key) const noexcept {
    if (!key.is_bound())
        return {};
    for (const std::optional<RosterEntry>& e : entries) {
        if (!e)
            break;
        if (e->key == key)
            return infra::OptRef<const RosterEntry>{*e};
    }
    return {};
}

infra::OptRef<const RosterEntry> DeviceRoster::holding(svc::PlayerIndex player) const noexcept {
    for (const std::optional<RosterEntry>& e : entries) {
        if (!e)
            break;
        if (e->player == player)
            return infra::OptRef<const RosterEntry>{*e};
    }
    return {};
}

std::span<const std::optional<RosterEntry>> DeviceRoster::listed() const noexcept {
    const auto end = std::ranges::find_if(entries, [](const auto& e) { return !e.has_value(); });
    return {entries.begin(), end};
}

}
