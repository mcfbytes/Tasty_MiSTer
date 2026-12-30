// SPDX-License-Identifier: GPL-3.0-or-later
#include <array>
#include <cstdint>
#include <optional>
#include <string_view>

#include "app/hd/icon_id.h"
#include "app/hd/page_description.h"
#include "ui/confirm_launch.h"
#include "ui/confirm_page.h"
#include "ui/page_context.h"
#include "ui/popup_answer.h"
#include "ui/hd_rows/hd_ask_row.h"
#include "ui/hd_rows/hd_close_row.h"
#include "ui/hd_rows/hd_header_row.h"
#include "ui/hd_rows/hd_push_row.h"
#include "ui/hd_rows/hd_save_row.h"
#include "ui/hd_rows/hd_separator_row.h"
#include "ui/hd_rows/hd_value_row.h"
#include "ui/options_lend.h"
#include "ui/options_surface.h"
#include "ui/saved_baseline.h"

namespace mister::ui {
namespace {

using Row = app::hd::PageDescription::Row;
using RowKind = app::hd::PageDescription::RowKind;

constexpr std::array<std::string_view, 2> kYesNo{"Yes", "No"};

Row row_of(
    RowKind kind,
    std::string_view label,
    app::hd::RowTier tier = app::hd::RowTier::Place,
    app::hd::IconId icon = app::hd::IconId::None
) {
    Row r = Row::of(kind, label);
    r.tier = tier;
    r.icon = icon;
    return r;
}

}

Row HdPushRow::describe(const RowView&) const {
    TASTY_SEAT_BODY(HdPushRow);
    Row r = row_of(RowKind::Submenu, spec_.label, spec_.tier, spec_.icon);
    r.enabled = spec_.enabled;
    return r;
}

std::optional<RowKey> HdPushRow::key() const {
    TASTY_SEAT_BODY(HdPushRow);
    return spec_.key ? spec_.key : std::optional<RowKey>{push_row_key(spec_.page)};
}

Transition HdPushRow::select(const RowCx&) {
    TASTY_SEAT_BODY(HdPushRow);
    if (!spec_.enabled)
        return Transition{};
    return Transition::push(spec_.page, spec_.arg);
}

Row HdCloseRow::describe(const RowView&) const {
    TASTY_SEAT_BODY(HdCloseRow);
    return row_of(RowKind::Action, spec_.label, spec_.tier);
}

Transition HdCloseRow::select(const RowCx&) {
    TASTY_SEAT_BODY(HdCloseRow);
    return Transition::close_all();
}

Row HdValueRow::describe(const RowView&) const {
    TASTY_SEAT_BODY(HdValueRow);
    Row r = row_of(RowKind::Value, label_.view());
    r.value = value_;
    return r;
}

Transition HdValueRow::select(const RowCx&) {
    TASTY_SEAT_BODY(HdValueRow);
    return Transition{};
}

Row HdHeaderRow::describe(const RowView&) const {
    TASTY_SEAT_BODY(HdHeaderRow);
    return row_of(RowKind::Header, label_);
}

Transition HdHeaderRow::select(const RowCx&) {
    TASTY_SEAT_BODY(HdHeaderRow);
    return Transition{};
}

Row HdSeparatorRow::describe(const RowView&) const {
    TASTY_SEAT_BODY(HdSeparatorRow);
    return row_of(RowKind::Separator, {});
}

Transition HdSeparatorRow::select(const RowCx&) {
    TASTY_SEAT_BODY(HdSeparatorRow);
    return Transition{};
}

bool HdAskRow::shown(const RowView&) const {
    TASTY_SEAT_BODY(HdAskRow);
    return spec_.offered;
}

std::optional<RowKey> HdAskRow::key() const {
    TASTY_SEAT_BODY(HdAskRow);
    return spec_.key;
}

Row HdAskRow::describe(const RowView&) const {
    TASTY_SEAT_BODY(HdAskRow);
    Row r = row_of(RowKind::Action, spec_.label, spec_.tier);
    r.value = spec_.value;
    return r;
}

Transition HdAskRow::select(const RowCx& cx) {
    TASTY_SEAT_BODY(HdAskRow);
    if (!spec_.offered || !cx.at.ctx.launches.confirm)
        return Transition{};
    ConfirmPage::Spec ask{};
    ask.title = spec_.label;
    ask.body = spec_.body;
    ask.choices = kYesNo;
    asked_ = cx.at.ctx.launches.confirm->mint();
    ask.ask = asked_;
    ask.initial = spec_.initial;
    return cx.at.ctx.launches.confirm->open(PageId::Confirm, ask);
}

std::optional<bool> HdAskRow::said(const PopupAnswer& answer) {
    TASTY_SEAT_BODY(HdAskRow);
    const auto confirmed = answer.answering<ConfirmAnswer>(asked_);
    if (!confirmed)
        return std::nullopt;
    return confirmed->choice && *confirmed->choice == RowIndex{0};
}

std::optional<RowKey> HdSaveRow::key() const {
    TASTY_SEAT_BODY(HdSaveRow);
    return RowKey::save();
}

Row HdSaveRow::describe(const RowView& cx) const {
    TASTY_SEAT_BODY(HdSaveRow);
    Row r{};
    r.kind = RowKind::Action;
    (void)r.label.assign("Save settings");
    if (cx.at.desk && cx.at.desk->unsaved(cx.at))
        (void)r.value.assign("Unsaved");
    return r;
}

Transition HdSaveRow::select(const RowCx& cx) {
    TASTY_SEAT_BODY(HdSaveRow);
    if (cx.at.options)
        cx.at.options->desk.save_config(cx.at);
    return Transition{};
}

}
