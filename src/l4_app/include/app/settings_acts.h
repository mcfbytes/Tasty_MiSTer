// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string_view>

#include "cores/core_profile.h"
#include "cores/registry.h"

namespace mister::app {

enum class SettingsActs : std::uint8_t { SaveAndReset, SaveOnly, Neither };

[[nodiscard]] constexpr SettingsActs settings_acts(const cores::CoreProfile& p) noexcept {
    if (p.config_codec && p.settings_in_startup_slot)
        return SettingsActs::SaveOnly;
    if (p.suppress_reset_status_write)
        return SettingsActs::Neither;
    return p.option_rows.empty() ? SettingsActs::SaveAndReset : SettingsActs::SaveOnly;
}

[[nodiscard]] inline SettingsActs declared_settings_acts(std::string_view conf_str_name) {
    return settings_acts(cores::profile_for(conf_str_name));
}

}
