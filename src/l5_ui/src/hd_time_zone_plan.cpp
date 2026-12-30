// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_time_zone_plan.h"

#include "app/ui_request.h"
#include "os/tz_name.h"
#include "ui/connect_text.h"
#include "ui/hd_plan_inputs.h"
#include "ui/hd_services_plan.h"
#include "ui/page_ask.h"
#include "ui/page_context.h"
#include "ui/settings/time_zones.h"
#include "ui/slot_range.h"
#include "ui/status_port.h"

namespace mister::ui {
namespace {

using RowKind = app::hd::PageDescription::RowKind;

constexpr SlotRange kZoneSlots = SlotRange::table(RowCount::truncating(kTimeZones.size()));

constexpr bool in_force(app::HostEditVerdict verdict) noexcept {
    return verdict == app::HostEditVerdict::Written || verdict == app::HostEditVerdict::Unchanged;
}

}

HdTimeZonePlan::HdTimeZonePlan(const HdPlanInputs&) : ConnectSlotPlan(kZoneSlots.total()) {
    TASTY_SEAT_BODY(HdTimeZonePlan);
}

PageId HdTimeZonePlan::id() const {
    TASTY_SEAT_BODY(HdTimeZonePlan);
    return PageId::HdTimeZonePick;
}

std::string_view HdTimeZonePlan::title() const {
    TASTY_SEAT_BODY(HdTimeZonePlan);
    return "Time zone";
}

void HdTimeZonePlan::refresh(PageCall&) {
    TASTY_SEAT_BODY(HdTimeZonePlan);
}

app::StatusDemand HdTimeZonePlan::status_demand() const {
    TASTY_SEAT_BODY(HdTimeZonePlan);
    return app::StatusDemand{};
}

infra::Tally HdTimeZonePlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdTimeZonePlan);
    return host_refusals_.sum(ConnectSlotPlan::refusals());
}

std::optional<app::HostEditVerdict> HdTimeZonePlan::verdict_(const PageView& at) const {
    if (!chosen_ || !at.ctx.status_port)
        return std::nullopt;
    const std::optional<app::Event::HostEdited> edit = at.ctx.status_port->answer_to(asked_);
    if (!edit || edit->edit != app::HostEdit::TimeZone)
        return std::nullopt;
    return edit->verdict;
}

Footnote HdTimeZonePlan::row_footnote(RowIndex, const PageView& at) const {
    TASTY_SEAT_BODY(HdTimeZonePlan);
    Footnote note{};
    const std::optional<app::HostEditVerdict> verdict = verdict_(at);
    if (verdict && !in_force(*verdict))
        (void)note.banner.assign(host_edit_words(app::HostEdit::TimeZone, *verdict));
    return note;
}

bool HdTimeZonePlan::slot_shown(SlotId slot, const PageView&) const {
    TASTY_SEAT_BODY(HdTimeZonePlan);
    return kZoneSlots.contains(slot);
}

app::hd::PageDescription::Row HdTimeZonePlan::slot_describe(SlotId slot, const PageView& at) const {
    TASTY_SEAT_BODY(HdTimeZonePlan);
    const std::optional<std::size_t> index = kZoneSlots.subscript_of(slot);
    if (!index)
        return connect_row(RowKind::Action, {});
    std::string_view mark;
    if (chosen_ == slot) {
        const std::optional<app::HostEditVerdict> verdict = verdict_(at);
        if (!verdict) {
            mark = "Saving...";
        } else {
            mark = in_force(*verdict) ? "Set" : "Not saved";
        }
    }
    return connect_row(RowKind::Action, kTimeZones[*index], mark);
}

Transition HdTimeZonePlan::slot_select(SlotId slot, PageCall& at) {
    TASTY_SEAT_BODY(HdTimeZonePlan);
    const std::optional<std::size_t> index = kZoneSlots.subscript_of(slot);
    if (!index)
        return Transition{};
    const std::optional<app::HostEditVerdict> settled = verdict_(at.view());
    if (settled && in_force(*settled))
        return Transition::pop();
    const auto zone = os::TzName::parse(kTimeZones[*index]);
    if (!zone) {
        host_refusals_.add();
        return Transition{};
    }
    const proto::CorrelationTag tag = push_tagged_ask(
        at.ctx.ui_requests,
        app::UiRequest::SetTimeZone{.zone = *zone}
    );
    if (!tag) {
        host_refusals_.add();
        return Transition{};
    }
    chosen_ = slot;
    asked_ = tag;
    return Transition{};
}

Transition HdTimeZonePlan::on_tick(PageCall& at) {
    TASTY_SEAT_BODY(HdTimeZonePlan);
    const std::optional<app::HostEditVerdict> settled = verdict_(at.view());
    return settled && in_force(*settled) ? Transition::pop() : Transition{};
}

}
