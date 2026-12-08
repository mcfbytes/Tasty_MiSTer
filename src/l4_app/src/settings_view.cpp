// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/settings_view.h"

#include <cstddef>
#include <string_view>

#include "svc/config/ini_document.h"
#include "svc/config/setting_traits.h"
#include "svc/config_snapshot.h"

namespace mister::app {
namespace {

[[nodiscard]] svc::SettingSource::SectionRef interned(SettingsView& view, std::string_view name) {
    using Ref = svc::SettingSource::SectionRef;
    SettingsView::SectionName clipped;
    (void)clipped.assign(name);
    for (std::size_t row = 1; row < SettingsView::kSections; ++row) {
        SettingsView::SectionName& slot = view.sections[row];
        if (slot.view() == clipped.view())
            return Ref::at(row);
        if (!slot.view().empty())
            continue;
        slot = clipped;
        return Ref::at(row);
    }
    return Ref{};
}

}

std::string_view SettingsView::section_name(svc::SettingSource source) const noexcept {
    const infra::OptRef<const SectionName> name = source.section.in(sections);
    return name ? name->view() : std::string_view{};
}

SettingsView settings_view_of(
    const svc::IniDocument& doc,
    const svc::config_parser::PassNames& names,
    const svc::ConfigSnapshot& cfg
) {
    SettingsView view{};
    const svc::SettingRuleStates rules = svc::evaluate_rules(cfg.values());
    for (const svc::SettingTraits& t : svc::kSettingTraits) {
        const svc::IniDocument::Source found = doc.source_of(t.id, names);
        SettingsViewEntry& entry = view.entries[infra::ordinal(t.id)];
        entry.source.kind = found.kind;
        if (found.kind != svc::SettingSource::Kind::Default)
            entry.source.section = interned(view, found.section);
        entry.rule = rules[infra::ordinal(t.id)];
    }
    view.stamp = doc.stamp();
    return view;
}

}
