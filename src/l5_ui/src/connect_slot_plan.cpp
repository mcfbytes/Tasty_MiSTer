// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/connect_slot_plan.h"

#include <utility>

#include "ui/confirm_launch.h"
#include "ui/confirm_page.h"
#include "ui/connect_port.h"
#include "ui/hd_plan_inputs.h"
#include "ui/page_context.h"
#include "ui/text_entry_launch.h"
#include "infra/tally.h"

namespace mister::ui {

ConnectSlotPlan::ConnectSlotPlan(RowCount slots) {
    TASTY_SEAT_BODY(ConnectSlotPlan);
    for (const RowIndex at : ui::rows(slots))
        order_.push_back(ConnectRow{.setting = false, .at = at});
}

void ConnectSlotPlan::insert_settings(SlotId before, RowCount count) {
    TASTY_SEAT_BODY(ConnectSlotPlan);
    auto pos = order_.begin();
    while (pos != order_.end() && (pos->setting || pos->at != before.row()))
        ++pos;
    for (const RowIndex at : ui::rows(count)) {
        pos = order_.insert(pos, ConnectRow{.setting = true, .at = at});
        ++pos;
    }
}

std::optional<ConnectSlotPlan::ConnectRow> ConnectSlotPlan::listed_(RowIndex i) const {
    TASTY_SEAT_BODY(ConnectSlotPlan);
    const infra::OptRef<const ConnectRow> row = RowSpan<const ConnectRow>{order_}.find(i);
    return row ? std::optional<ConnectRow>{*row} : std::nullopt;
}

RowCount ConnectSlotPlan::row_count() const {
    TASTY_SEAT_BODY(ConnectSlotPlan);
    return RowCount::truncating(order_.size());
}

bool ConnectSlotPlan::row_shown(RowIndex i, const PageView& at) const {
    TASTY_SEAT_BODY(ConnectSlotPlan);
    const std::optional<ConnectRow> row = listed_(i);
    if (!row)
        return false;
    if (!row->setting)
        return slot_shown(SlotId::at(row->at), at);
    const infra::OptRef<IRow> setting = setting_row_(row->at);
    return setting && setting->shown(setting_view_(at));
}

std::optional<RowKey> ConnectSlotPlan::row_key(RowIndex i) const {
    TASTY_SEAT_BODY(ConnectSlotPlan);
    const std::optional<ConnectRow> row = listed_(i);
    if (!row || !row->setting)
        return std::nullopt;
    const infra::OptRef<IRow> setting = setting_row_(row->at);
    return setting ? setting->key() : std::nullopt;
}

app::hd::PageDescription::Row ConnectSlotPlan::row_describe(RowIndex i, const PageView& at) const {
    TASTY_SEAT_BODY(ConnectSlotPlan);
    const std::optional<ConnectRow> row = listed_(i);
    if (!row)
        return app::hd::PageDescription::Row{};
    if (!row->setting)
        return slot_describe(SlotId::at(row->at), at);
    const infra::OptRef<IRow> setting = setting_row_(row->at);
    return setting ? setting->describe(setting_view_(at)) : app::hd::PageDescription::Row{};
}

Transition ConnectSlotPlan::row_select(RowIndex i, PageCall& at) {
    TASTY_SEAT_BODY(ConnectSlotPlan);
    const std::optional<ConnectRow> row = listed_(i);
    if (!row)
        return Transition{};
    if (!row->setting)
        return slot_select(SlotId::at(row->at), at);
    const infra::OptRef<IRow> setting = setting_row_(row->at);
    return setting ? setting->select(setting_cx_(at)) : Transition{};
}

Transition ConnectSlotPlan::row_step(RowIndex i, CycleDir dir, PageCall& at) {
    TASTY_SEAT_BODY(ConnectSlotPlan);
    const std::optional<ConnectRow> row = listed_(i);
    if (!row || !row->setting)
        return Transition{};
    const infra::OptRef<IRow> setting = setting_row_(row->at);
    return setting ? setting->step(dir, setting_cx_(at)) : Transition{};
}

std::optional<Transition> ConnectSlotPlan::row_answer(const PopupAnswer& answer, PageCall& at) {
    TASTY_SEAT_BODY(ConnectSlotPlan);
    for (const ConnectRow& row : order_) {
        if (!row.setting)
            continue;
        const infra::OptRef<IRow> setting = setting_row_(row.at);
        if (!setting)
            continue;
        const std::optional<Transition> said = setting->answer(answer, at);
        if (said)
            return said;
    }
    return std::nullopt;
}

infra::Tally ConnectSlotPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(ConnectSlotPlan);
    return refusals_;
}

const ConnectViews& ConnectSlotPlan::views(const PageView& at) const noexcept {
    return at.ctx.connect.views();
}

bool ConnectSlotPlan::send(const svc::connect::ConnectRequest& request, PageCall& at) {
    if (at.ctx.connect.send(request))
        return true;
    refusals_.add();
    return false;
}

Transition ConnectSlotPlan::ask(
    SlotId slot,
    std::string_view title,
    std::span<const std::string_view> body,
    std::span<const std::string_view> choices,
    RowIndex initial,
    bool replace,
    PageCall& at
) {
    if (!at.ctx.launches.confirm) {
        refusals_.add();
        return Transition{};
    }
    asked_ = slot;
    ConfirmPage::Spec spec{};
    spec.title = title;
    spec.body = body;
    spec.choices = choices;
    confirm_ticket_ = at.ctx.launches.confirm->mint();
    spec.ask = confirm_ticket_;
    spec.initial = initial;
    return at.ctx.launches.confirm->open(PageId::Confirm, spec, replace);
}

Transition ConnectSlotPlan::request_text(
    SlotId slot,
    TextEntryKind kind,
    std::string_view title,
    bool replace,
    PageCall& at
) {
    if (!at.ctx.launches.entry) {
        refusals_.add();
        return Transition{};
    }
    asked_ = slot;
    entry_ticket_ = at.ctx.launches.entry->mint();
    TextEntryRequest req{.kind = kind, .title = std::string{title}, .ask = entry_ticket_};
    return at.ctx.launches.entry->open(PageId::TextEntry, std::move(req), replace);
}

std::optional<Transition> ConnectSlotPlan::answer(const PopupAnswer& answer, PageCall& at) {
    TASTY_SEAT_BODY(ConnectSlotPlan);
    if (const auto confirmed = answer.answering<ConfirmAnswer>(confirm_ticket_))
        return deliver(*confirmed, *this, at);
    if (const auto typed = answer.answering<TextAnswer>(entry_ticket_))
        return deliver(*typed, *this, at);
    return std::nullopt;
}

Transition ConnectSlotPlan::on_confirm(RowIndex choice, PageCall& at) {
    TASTY_SEAT_BODY(ConnectSlotPlan);
    return slot_confirmed(asked_, choice, at);
}

Transition ConnectSlotPlan::on_entered(const TextEntryResult& result, PageCall& at) {
    TASTY_SEAT_BODY(ConnectSlotPlan);
    return slot_entered(asked_, result, at);
}

}
