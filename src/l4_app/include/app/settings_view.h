// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <string_view>

#include "infra/fixed_str.h"
#include "infra/message_sum.h"
#include "infra/prelude.h"
#include "infra/xthread/telemetry.h"
#include "svc/config/ini_stamp.h"
#include "svc/config/setting_id.h"
#include "svc/config/setting_rule.h"
#include "svc/config/setting_source.h"
#include "svc/config_parser.h"

namespace mister::svc {
class IniDocument;
class ConfigSnapshot;
}

namespace mister::app {

struct SettingsViewEntry {
    svc::SettingSource source{};
    svc::SettingRuleState rule{};
    friend constexpr bool operator==(const SettingsViewEntry&, const SettingsViewEntry&) = default;
};

struct SettingsView {

    static constexpr std::size_t kSections = 8;
    using SectionName = infra::FixedStr<64, infra::StrFit::Clip>;

    std::array<SettingsViewEntry, svc::kSettingCount> entries{};
    std::array<SectionName, kSections> sections{};

    svc::IniStamp stamp{};

    [[nodiscard]] constexpr const SettingsViewEntry& of(svc::SettingId id) const noexcept {
        return entries[infra::ordinal(id)];
    }

    [[nodiscard]] std::string_view section_name(svc::SettingSource source) const noexcept;
};

using SettingsViewCell = xthread::Telemetry<SettingsView, SeatTag::Main>;

[[nodiscard]] SettingsView settings_view_of(
    const svc::IniDocument& doc,
    const svc::config_parser::PassNames& names,
    const svc::ConfigSnapshot& cfg
);

}
