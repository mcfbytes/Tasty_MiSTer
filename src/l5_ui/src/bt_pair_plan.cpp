// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/bt_pair_plan.h"

#include <optional>
#include <utility>

#include "infra/message_sum.h"
#include "infra/opt_ref.h"
#include "os/connect/bt_kind.h"
#include "svc/connect/bt_page_mode.h"
#include "svc/connect/connect_request.h"
#include "ui/connect_text.h"
#include "ui/hd_plan_inputs.h"
#include "ui/slot_range.h"
#include "ui/page_context.h"
#include "ui/privacy_mask.h"

namespace mister::ui {
namespace {

using RowKind = app::hd::PageDescription::RowKind;
using Request = svc::connect::ConnectRequest;
using Ask = BtPromptRows::Ask;

enum class Slot : std::uint8_t { Headline, First, Second, Cancel, Count };
constexpr SlotRange kDevices = SlotRange::after_named<Slot>(
    RowCount::truncating(svc::connect::BtDeviceView::kRows)
);
constexpr SlotRange kShowAll = SlotRange::after(kDevices, kOneRow);

std::string_view first_label(Ask ask) {
    switch (ask) {
        case Ask::YesNo:
            return "Yes";
        case Ask::AcceptReject:
            return "Accept";
        case Ask::EnterPasskey:
            return "Enter passkey";
        case Ask::EnterPin:
            return "Enter PIN";
        case Ask::None:
            break;
    }
    return {};
}

}

BtPairPlan::BtPairPlan(const HdPlanInputs& in)
    : ConnectSlotPlan(kShowAll.total()),
      start_(in.arg.pair_start().value_or(PairStart::Pick)) {
    TASTY_SEAT_BODY(BtPairPlan);

    if (in.at.ctx.bt_reset_before_pair)
        (void)send(infra::make<Request>(Request::BtResetAdapter{}), in.at);
}

PageId BtPairPlan::id() const {
    TASTY_SEAT_BODY(BtPairPlan);
    return PageId::BtPair;
}

std::string_view BtPairPlan::title() const {
    TASTY_SEAT_BODY(BtPairPlan);
    return "Pair controller";
}

bool BtPairPlan::remembers_focus() const noexcept {
    TASTY_SEAT_BODY(BtPairPlan);
    return false;
}

ConnectDemand BtPairPlan::connect_demand() const {
    TASTY_SEAT_BODY(BtPairPlan);
    return ConnectDemand::bluetooth(
        show_all_ ? svc::connect::BtPageMode::PairingAll : svc::connect::BtPageMode::Pairing,
        start_
    );
}

void BtPairPlan::on_focus_moved(PageCall&) {
    TASTY_SEAT_BODY(BtPairPlan);
    start_ = PairStart::Pick;
}

void BtPairPlan::refresh(PageCall& at) {
    TASTY_SEAT_BODY(BtPairPlan);
    const std::optional<BtPromptRows> prompt = prompt_(at.view());
    shown_gen_ = prompt ? std::optional<svc::connect::PromptGen>{prompt->gen} : std::nullopt;
}

bool BtPairPlan::holds_pairing() const {
    TASTY_SEAT_BODY(BtPairPlan);
    return true;
}

std::optional<BtPromptRows> BtPairPlan::prompt_(const PageView& at) const {
    if (!views(at).prompt || !views(at).prompt->prompt)
        return std::nullopt;
    return BtPromptRows::of(*views(at).prompt->prompt);
}

bool BtPairPlan::slot_shown(SlotId slot, const PageView& at) const {
    TASTY_SEAT_BODY(BtPairPlan);
    const std::optional<BtPromptRows> prompt = prompt_(at);
    if (slot.is(Slot::Headline))
        return true;
    if (slot.is(Slot::First))
        return prompt && prompt->ask != Ask::None;
    if (slot.is(Slot::Second))
        return prompt && (prompt->ask == Ask::YesNo || prompt->ask == Ask::AcceptReject);
    if (slot.is(Slot::Cancel))
        return prompt.has_value();
    if (prompt)
        return false;
    if (slot == kShowAll.first())
        return true;
    infra::OptRef<const svc::connect::BtDeviceViewRow> row = device_at(views(at), kDevices, slot);
    return row.has_value() && (show_all_ || os::connect::bt_kind_is_input(row->kind));
}

app::hd::PageDescription::Row BtPairPlan::slot_describe(SlotId slot, const PageView& at) const {
    TASTY_SEAT_BODY(BtPairPlan);
    const std::optional<BtPromptRows> prompt = prompt_(at);
    switch (slot.named<Slot>()) {
        case Slot::Headline:
            if (prompt)
                return connect_row(RowKind::Value, prompt->headline, prompt->value);
            return connect_row(RowKind::Value, "Bluetooth", bt_cell(views(at).bt).view());
        case Slot::First:
            return connect_row(
                RowKind::Action,
                prompt ? first_label(prompt->ask) : std::string_view{}
            );
        case Slot::Second:
            return connect_row(
                RowKind::Action,
                prompt && prompt->ask == Ask::YesNo ? "No" : "Reject"
            );
        case Slot::Cancel:
            return connect_row(RowKind::Action, "Cancel pairing");
        case Slot::Count:
            break;
    }
    if (slot == kShowAll.first())
        return connect_row(RowKind::Value, "Show all devices", show_all_ ? "On" : "Off");
    infra::OptRef<const svc::connect::BtDeviceViewRow> row = device_at(views(at), kDevices, slot);
    if (!row)
        return connect_row(RowKind::Action, {});
    const std::string_view mark = row->connected ? "connected" : (row->paired ? "paired" : "");
    return connect_row(RowKind::Value, bt_row_name(*row, privacy_mask_of(at.ctx)), mark);
}

bool BtPairPlan::answer_(svc::connect::PromptAnswer answer, PageCall& at) {
    const std::optional<BtPromptRows> prompt = prompt_(at.view());

    if (!prompt || !shown_gen_ || prompt->gen != *shown_gen_)
        return false;
    Request::BtAnswer reply{};
    reply.gen = *shown_gen_;
    reply.answer = answer;
    return send(infra::make<Request>(reply), at);
}

Transition BtPairPlan::slot_select(SlotId slot, PageCall& at) {
    TASTY_SEAT_BODY(BtPairPlan);
    const std::optional<BtPromptRows> prompt = prompt_(at.view());
    switch (slot.named<Slot>()) {
        case Slot::Headline:
            return Transition{};
        case Slot::First:
            if (!prompt || !shown_gen_ || prompt->gen != *shown_gen_)
                return Transition{};

            if (prompt->ask == Ask::EnterPasskey) {
                entry_gen_ = shown_gen_;
                return request_text(slot, TextEntryKind::Passkey, "Passkey", false, at);
            }
            if (prompt->ask == Ask::EnterPin) {
                entry_gen_ = shown_gen_;
                return request_text(slot, TextEntryKind::Pin, "PIN", false, at);
            }
            (void)answer_(svc::connect::PromptAnswer::Accept, at);
            return Transition{};
        case Slot::Second:
            (void)answer_(svc::connect::PromptAnswer::Reject, at);
            return Transition{};
        case Slot::Cancel:
            (void)answer_(svc::connect::PromptAnswer::Cancel, at);
            return Transition{};
        case Slot::Count:
            break;
    }
    if (slot == kShowAll.first()) {
        show_all_ = !show_all_;
        return Transition{};
    }
    if (infra::OptRef<const svc::connect::BtDeviceViewRow>
            row = device_at(views(at.view()), kDevices, slot)) {
        start_ = PairStart::Pick;
        (void)send(infra::make<Request>(Request::BtPair{row->addr}), at);
    }
    return Transition{};
}

Transition BtPairPlan::slot_entered(SlotId slot, const TextEntryResult& result, PageCall& at) {
    TASTY_SEAT_BODY(BtPairPlan);
    (void)slot;
    const std::optional<BtPromptRows> prompt = prompt_(at.view());
    const std::optional<svc::connect::PromptGen> opened = std::exchange(entry_gen_, std::nullopt);
    if (!prompt || !opened || prompt->gen != *opened)
        return Transition::pop();
    Request::BtAnswer reply{};
    reply.gen = *opened;
    reply.answer = svc::connect::PromptAnswer::Accept;
    if (const auto key = infra::as<TextEntryResult::Passkey>(result))
        reply.passkey = key->value;
    if (const auto pin = infra::as<TextEntryResult::Pin>(result))
        reply.pin = pin->value;

    return send(infra::make<Request>(reply), at) ? Transition::pop() : Transition{};
}

}
