// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>

#include "svc/config/setting_edit.h"
#include "svc/config/setting_id.h"
#include "svc/config/setting_value.h"

namespace mister::svc {

struct ConfigValues;
class ConfigSnapshot;

enum class SettingForm : std::uint8_t { Number, Text, List };

[[nodiscard]] SettingForm setting_form_of(SettingId id) noexcept;

[[nodiscard]] SettingValue setting_value_in(const ConfigValues& values, SettingId id);
[[nodiscard]] SettingValue setting_value_in(const ConfigSnapshot& snapshot, SettingId id);

[[nodiscard]] SettingValue setting_built_in(SettingId id);

[[nodiscard]] std::optional<SettingValue> setting_entry_in(
    const ConfigValues& values,
    SettingId id,
    SettingEdit::EntryIndex at
);
[[nodiscard]] std::optional<SettingValue> setting_entry_in(
    const ConfigSnapshot& snapshot,
    SettingId id,
    SettingEdit::EntryIndex at
);

}
