// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/bt_devices_plan.h"

#include <array>

#include "infra/message_sum.h"
#include "infra/opt_ref.h"
#include "svc/connect/bt_device_view.h"
#include "svc/connect/bt_page_mode.h"
#include "svc/connect/connect_request.h"
#include "ui/connect_text.h"
#include "ui/hd_plan_inputs.h"
#include "ui/privacy_mask.h"
#include "ui/slot_range.h"

namespace mister::ui {
namespace {

using RowKind = app::hd::PageDescription::RowKind;
using Request = svc::connect::ConnectRequest;

constexpr std::array<std::string_view, 3> kWhenIdle{"Connect", "Remove", "Back"};
constexpr std::array<std::string_view, 3> kWhenConnected{"Disconnect", "Remove", "Back"};
constexpr std::array<std::string_view, 2> kYesNo{"Yes", "No"};
constexpr SlotRange kPaired = SlotRange::table(
    RowCount::truncating(svc::connect::BtDeviceView::kRows)
);
constexpr RowIndex kAct = RowIndex::truncating(0);
constexpr RowIndex kRemove = RowIndex::truncating(1);
constexpr RowIndex kYes = RowIndex::truncating(0);
constexpr RowIndex kOnNo = RowIndex::truncating(1);

infra::OptRef<const svc::connect::BtDeviceViewRow> paired_at(
    const ConnectViews& views,
    SlotId slot
) {
    const std::optional<std::size_t> want = kPaired.subscript_of(slot);
    if (!views.devices || !want)
        return std::nullopt;
    std::size_t seen = 0;
    for (const auto& row : views.devices->rows) {
        if (!row)
            break;
        if (!row->paired)
            continue;
        if (seen++ == *want)
            return infra::OptRef<const svc::connect::BtDeviceViewRow>{*row};
    }
    return std::nullopt;
}

}

BtDevicesPlan::BtDevicesPlan(const HdPlanInputs&) : ConnectSlotPlan(kPaired.total()) {
    TASTY_SEAT_BODY(BtDevicesPlan);
}

PageId BtDevicesPlan::id() const {
    TASTY_SEAT_BODY(BtDevicesPlan);
    return PageId::BtDevices;
}

std::string_view BtDevicesPlan::title() const {
    TASTY_SEAT_BODY(BtDevicesPlan);
    return "Paired controllers";
}

bool BtDevicesPlan::remembers_focus() const noexcept {
    TASTY_SEAT_BODY(BtDevicesPlan);
    return false;
}

ConnectDemand BtDevicesPlan::connect_demand() const {
    TASTY_SEAT_BODY(BtDevicesPlan);
    return ConnectDemand::bluetooth(svc::connect::BtPageMode::Paired, PairStart::Pick);
}

bool BtDevicesPlan::slot_shown(SlotId slot, const PageView& at) const {
    TASTY_SEAT_BODY(BtDevicesPlan);
    return paired_at(views(at), slot).has_value();
}

app::hd::PageDescription::Row BtDevicesPlan::slot_describe(SlotId slot, const PageView& at) const {
    TASTY_SEAT_BODY(BtDevicesPlan);
    const infra::OptRef<const svc::connect::BtDeviceViewRow> row = paired_at(views(at), slot);
    if (!row)
        return connect_row(RowKind::Action, {});
    return connect_row(
        RowKind::Value,
        bt_row_name(*row, privacy_mask_of(at.ctx)),
        row->connected ? "connected" : ""
    );
}

Transition BtDevicesPlan::slot_select(SlotId slot, PageCall& at) {
    TASTY_SEAT_BODY(BtDevicesPlan);
    const infra::OptRef<const svc::connect::BtDeviceViewRow> row = paired_at(
        views(at.view()),
        slot
    );
    if (!row)
        return Transition{};
    asked_ = row->addr;
    asked_connected_ = row->connected;
    removing_ = false;
    scratch_.assign(bt_row_name(*row, privacy_mask_of(at.ctx)));
    return ask(slot, scratch_, {}, asked_connected_ ? kWhenConnected : kWhenIdle, kAct, false, at);
}

Transition BtDevicesPlan::slot_confirmed(SlotId slot, RowIndex choice, PageCall& at) {
    TASTY_SEAT_BODY(BtDevicesPlan);
    if (removing_) {
        if (choice == kYes)
            (void)send(infra::make<Request>(Request::BtRemove{asked_}), at);
        return Transition::pop();
    }
    if (choice == kAct) {
        (void)send(
            asked_connected_ ? infra::make<Request>(Request::BtDisconnect{asked_})
                             : infra::make<Request>(Request::BtConnect{asked_}),
            at
        );
        return Transition::pop();
    }
    if (choice == kRemove) {
        removing_ = true;
        std::string title{"Remove "};
        title.append(scratch_).append("?");
        scratch_ = title;
        return ask(slot, scratch_, {}, kYesNo, kOnNo, true, at);
    }
    return Transition::pop();
}

}
