// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/wifi_saved_plan.h"

#include <array>

#include <optional>

#include "infra/message_sum.h"
#include "infra/opt_ref.h"
#include "svc/connect/connect_request.h"
#include "ui/connect_text.h"
#include "ui/hd_plan_inputs.h"
#include "ui/privacy_mask.h"
#include "ui/slot_range.h"

namespace mister::ui {
namespace {

using RowKind = app::hd::PageDescription::RowKind;
using Request = svc::connect::ConnectRequest;

constexpr std::array<std::string_view, 2> kYesNo{"Yes", "No"};
constexpr std::array<std::string_view, 1> kBody{"It will not reconnect by itself."};
constexpr RowIndex kOnNo = RowIndex::truncating(1);
constexpr RowIndex kYes = RowIndex::truncating(0);
constexpr std::string_view kHidden = "(hidden)";
constexpr SlotRange kSaved = SlotRange::table(
    RowCount::truncating(svc::connect::WifiSavedView::kRows)
);

infra::OptRef<const svc::connect::WifiSavedViewRow> saved_at(
    const ConnectViews& views,
    SlotId slot
) {
    const std::optional<std::size_t> at = kSaved.subscript_of(slot);
    if (!views.saved || !at)
        return std::nullopt;
    const auto& row = views.saved->rows[*at];
    if (!row)
        return {};
    return infra::OptRef<const svc::connect::WifiSavedViewRow>{*row};
}

}

WifiSavedPlan::WifiSavedPlan(const HdPlanInputs&) : ConnectSlotPlan(kSaved.total()) {
    TASTY_SEAT_BODY(WifiSavedPlan);
}

PageId WifiSavedPlan::id() const {
    TASTY_SEAT_BODY(WifiSavedPlan);
    return PageId::WifiSaved;
}

std::string_view WifiSavedPlan::title() const {
    TASTY_SEAT_BODY(WifiSavedPlan);
    return "Saved networks";
}

bool WifiSavedPlan::remembers_focus() const noexcept {
    TASTY_SEAT_BODY(WifiSavedPlan);
    return false;
}

ConnectDemand WifiSavedPlan::connect_demand() const {
    TASTY_SEAT_BODY(WifiSavedPlan);
    return ConnectDemand::wifi_page();
}

bool WifiSavedPlan::slot_shown(SlotId slot, const PageView& at) const {
    TASTY_SEAT_BODY(WifiSavedPlan);
    return saved_at(views(at), slot).has_value();
}

app::hd::PageDescription::Row WifiSavedPlan::slot_describe(SlotId slot, const PageView& at) const {
    TASTY_SEAT_BODY(WifiSavedPlan);
    infra::OptRef<const svc::connect::WifiSavedViewRow> row = saved_at(views(at), slot);
    if (!row)
        return connect_row(RowKind::Action, kHidden);
    const os::connect::Ssid::Display name = row->ssid.display();
    const std::string_view mark = row->current ? "connected" : (row->disabled ? "disabled" : "");
    if (name.view().empty())
        return connect_row(RowKind::Value, kHidden, mark);
    const std::string shown = privacy_mask_of(at.ctx)
                                  .shown(PrivateKind::WifiName, name.view(), false);
    return connect_row(RowKind::Value, shown, mark);
}

Transition WifiSavedPlan::slot_select(SlotId slot, PageCall& at) {
    TASTY_SEAT_BODY(WifiSavedPlan);
    infra::OptRef<const svc::connect::WifiSavedViewRow> row = saved_at(views(at.view()), slot);
    if (!row)
        return Transition{};
    asked_ = row->ssid;
    const std::string shown = privacy_mask_of(at.ctx)
                                  .shown(PrivateKind::WifiName, row->ssid.display().view(), false);
    scratch_.assign("Forget ").append(shown).append("?");
    return ask(slot, scratch_, kBody, kYesNo, kOnNo, false, at);
}

Transition WifiSavedPlan::slot_confirmed(SlotId slot, RowIndex choice, PageCall& at) {
    TASTY_SEAT_BODY(WifiSavedPlan);
    (void)slot;
    if (choice == kYes)
        (void)send(infra::make<Request>(Request::WifiForget{asked_}), at);
    return Transition::pop();
}

}
