// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "app/hd/icon_id.h"
#include "app/input/device_roster.h"
#include "infra/percent.h"
#include "svc/config/setting_id.h"
#include "svc/types.h"

namespace mister::ui {

struct PageContext;
class PrivacyMask;

[[nodiscard]] const app::input::DeviceRoster* controller_roster(const PageContext& ctx) noexcept;
[[nodiscard]] app::hd::IconId device_kind_icon(app::input::DeviceKind kind) noexcept;
[[nodiscard]] app::hd::IconId device_bus_icon(app::input::DeviceBus bus) noexcept;
[[nodiscard]] std::string_view device_kind_word(app::input::DeviceKind kind) noexcept;
[[nodiscard]] std::string_view device_bus_word(app::input::DeviceBus bus) noexcept;

[[nodiscard]] std::optional<infra::Percent> device_battery(
    const PageContext& ctx,
    const app::input::RosterEntry& entry
);

[[nodiscard]] app::hd::IconId battery_icon(std::optional<infra::Percent> level) noexcept;

[[nodiscard]] std::string device_name_shown(
    const PageContext& ctx,
    const app::input::RosterEntry& entry
);

[[nodiscard]] std::string device_name_shown(
    const PrivacyMask& mask,
    const app::input::RosterEntry& entry
);

[[nodiscard]] std::string_view player_word(svc::PlayerIndex player) noexcept;

[[nodiscard]] std::optional<std::string_view> player_short_word(svc::PlayerIndex player) noexcept;

[[nodiscard]] svc::SettingId player_lock_key(svc::PlayerIndex player) noexcept;

}
