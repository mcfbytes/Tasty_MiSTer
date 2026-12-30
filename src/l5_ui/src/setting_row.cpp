// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/settings/setting_row.h"

#include "infra/percent.h"
#include "ui/row_cx.h"
#include "ui/settings/setting_host.h"
#include "ui/settings/setting_placement.h"
#include "ui/settings/setting_words.h"
#include "ui/transition.h"

namespace mister::ui {
namespace {

using Row = app::hd::PageDescription::Row;
using RowKind = app::hd::PageDescription::RowKind;

constexpr RowKind row_kind_of(SettingWidget widget) noexcept {
    switch (widget) {
        case SettingWidget::Toggle:
            return RowKind::Toggle;
        case SettingWidget::Choice:
        case SettingWidget::Stepper:
        case SettingWidget::DecimalStepper:
            return RowKind::Value;
        case SettingWidget::NoRow:
        case SettingWidget::Pair:
        case SettingWidget::Structured:
        case SettingWidget::ListEditor:
        case SettingWidget::DevicePick:
        case SettingWidget::SequenceCapture:
        case SettingWidget::FilePick:
        case SettingWidget::CorePick:
        case SettingWidget::TextEntry:
            return RowKind::Submenu;
    }
    return RowKind::Value;
}

}

std::optional<svc::SettingId> setting_of_row_key(RowKey key) noexcept {
    for (const SettingWords& w : kSettingWords) {
        if (setting_row_key(w.id) == key)
            return w.id;
    }
    return std::nullopt;
}

std::optional<RowKey> SettingRow::key() const {
    TASTY_SEAT_BODY(SettingRow);
    return setting_row_key(id_);
}

Row SettingRow::describe(const RowView& cx) const {
    TASTY_SEAT_BODY(SettingRow);
    const SettingPlacement& place = placement_of(id_);
    Row row{};
    (void)row.label.assign(words_of(id_).label);
    row.icon = place.icon;
    row.kind = row_kind_of(place.widget);
    row.enabled = false;
    if (!cx.settings)
        return row;
    const ISettingHost::Shown shown = cx.settings->shown(id_, cx.at);
    row.value = shown.value;
    row.value_icon = shown.value_icon;
    row.marks = shown.marks;
    row.enabled = shown.enabled;
    row.steps = shown.enabled && shown.steps;
    if (row.kind == RowKind::Toggle)
        row.fill = shown.on ? infra::Percent::kFull : infra::Percent{};
    return row;
}

Transition SettingRow::select(const RowCx& cx) {
    TASTY_SEAT_BODY(SettingRow);
    if (cx.settings)
        return cx.settings->open(id_, cx.at);
    return Transition{};
}

Transition SettingRow::step(CycleDir dir, const RowCx& cx) {
    TASTY_SEAT_BODY(SettingRow);
    if (cx.settings)
        cx.settings->step(id_, dir, cx.at);
    return Transition{};
}

}
