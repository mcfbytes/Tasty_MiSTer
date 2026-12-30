// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/settings/setting_jump_row.h"

#include <string>

#include "ui/page_arg.h"
#include "ui/row_cx.h"
#include "ui/settings/front_end_bg_row.h"
#include "ui/settings/setting_format.h"
#include "ui/settings/setting_group.h"
#include "ui/settings/setting_host.h"
#include "ui/settings/setting_placement.h"
#include "ui/settings/setting_query.h"
#include "ui/settings/setting_row.h"
#include "ui/settings/setting_search.h"
#include "ui/settings/setting_words.h"
#include "ui/transition.h"

namespace mister::ui {
namespace {

std::string_view status_label(StatusSetting status) noexcept {
    switch (status) {
        case StatusSetting::FrontEndBackground:
            return kFrontEndBgTitle;
        case StatusSetting::Volume:
        case StatusSetting::Mute:
        case StatusSetting::CoreVolume:
        case StatusSetting::CoreAudioFilter:
        case StatusSetting::kCount:
            break;
    }
    return {};
}

std::optional<SettingGroup> status_group_of(StatusSetting status) noexcept {
    for (const SettingLayoutRow& r : kSettingLayout)
        if (r.kind == SettingLayoutRow::Kind::Status && r.status == status)
            return r.group;
    return std::nullopt;
}

}

SettingJumpRow::SettingJumpRow(svc::SettingId id, Shows shows)
    : id_(id),
      target_(setting_home_of(id)),
      shows_(shows) {
    if (shows_ == Shows::Path)
        (void)path_.assign(SettingSearch::path_of(id));
}

SettingJumpRow::SettingJumpRow(StatusSetting status)
    : id_(svc::SettingId::kCount),
      target_(svc::SettingId::kCount),
      shows_(Shows::Path),
      status_(status) {
    (void)path_.assign(SettingSearch::path_of(status));
}

std::optional<RowKey> SettingJumpRow::key() const {
    TASTY_SEAT_BODY(SettingJumpRow);
    if (status_ != StatusSetting::kCount)
        return front_end_bg_row_key();
    return setting_row_key(id_);
}

app::hd::PageDescription::Row SettingJumpRow::describe(const RowView& cx) const {
    TASTY_SEAT_BODY(SettingJumpRow);
    app::hd::PageDescription::Row row{};
    row.kind = app::hd::PageDescription::RowKind::Value;
    if (status_ != StatusSetting::kCount) {
        (void)row.label.assign(status_label(status_));
        row.value = path_;
        return row;
    }
    (void)row.label.assign(words_of(id_).label);
    row.icon = placement_of(id_).icon;
    if (!cx.settings) {
        if (shows_ == Shows::Path)
            row.value = path_;
        return row;
    }
    const ISettingHost::Shown shown = cx.settings->shown(id_, cx.at);
    row.marks = shown.marks;
    if (shows_ == Shows::Path) {
        row.value = path_;
        return row;
    }
    row.value = shown.value;
    row.value_icon = shown.value_icon;
    return row;
}

Transition SettingJumpRow::select(const RowCx& cx) {
    TASTY_SEAT_BODY(SettingJumpRow);
    const bool on_status = status_ != StatusSetting::kCount;
    const std::optional<SettingGroup> group = on_status ? status_group_of(status_)
                                                        : setting_group_of(target_);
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
            const bool everyday = on_status || placement_of(target_).tier == SettingTier::Everyday;
            const SettingTier tier = everyday ? SettingTier::Everyday : SettingTier::More;
            std::optional<svc::SettingId> focus;
            if (!on_status)
                focus = target_;
            return Transition::push(
                PageId::HdSettingsGroup,
                PageArg{SettingQuery{
                    SettingQuery::ByGroup{.group = *group, .tier = tier, .focus = focus}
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
