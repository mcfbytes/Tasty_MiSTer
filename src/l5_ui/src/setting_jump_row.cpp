// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/settings/setting_jump_row.h"

#include "ui/page_arg.h"
#include "ui/row_cx.h"
#include "ui/settings/setting_format.h"
#include "ui/settings/setting_group.h"
#include "ui/settings/setting_host.h"
#include "ui/settings/setting_placement.h"
#include "ui/settings/setting_query.h"
#include "ui/settings/setting_row.h"
#include "ui/settings/setting_words.h"
#include "ui/transition.h"

namespace mister::ui {

SettingJumpRow::SettingJumpRow(svc::SettingId id) noexcept
    : id_(id),
      target_(setting_home_of(id)) {}

std::optional<RowKey> SettingJumpRow::key() const {
    TASTY_SEAT_BODY(SettingJumpRow);
    return setting_row_key(id_);
}

app::hd::PageDescription::Row SettingJumpRow::describe(const RowCx& cx) const {
    TASTY_SEAT_BODY(SettingJumpRow);
    app::hd::PageDescription::Row row{};
    row.kind = app::hd::PageDescription::RowKind::Value;
    (void)row.label.assign(words_of(id_).label);
    row.icon = placement_of(id_).icon;
    if (!cx.settings)
        return row;
    const ISettingHost::Shown shown = cx.settings->shown(id_);
    row.value = shown.value;
    row.value_icon = shown.value_icon;
    row.marks = shown.marks;
    return row;
}

Transition SettingJumpRow::select(const RowCx& cx) {
    TASTY_SEAT_BODY(SettingJumpRow);
    const std::optional<SettingGroup> group = setting_group_of(target_);
    if (!group) {
        if (cx.settings)
            cx.settings->refuse();
        return Transition{};
    }
    const SettingGroupInfo& info = group_info(*group);
    switch (info.drawn) {
        case SettingGroupInfo::Drawn::Plan:
            return Transition::push(info.page);
        case SettingGroupInfo::Drawn::Generic: {
            const SettingTier tier = placement_of(target_).tier == SettingTier::Everyday
                ? SettingTier::Everyday
                : SettingTier::More;
            return Transition::push(
                PageId::HdSettingsGroup,
                PageArg{SettingQuery{
                    SettingQuery::ByGroup{.group = *group, .tier = tier, .focus = target_}
                }}
            );
        }
        case SettingGroupInfo::Drawn::Unbuilt:
            break;
    }
    if (cx.settings)
        cx.settings->refuse();
    return Transition{};
}

}
