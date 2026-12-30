// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_date_time_plan.h"

#include <cstddef>
#include <cstdint>
#include <optional>

#include "app/hd/row_marks.h"
#include "app/ui_request.h"
#include "infra/opt_ref.h"
#include "infra/percent.h"
#include "os/time_facts.h"
#include "ui/connect_text.h"
#include "ui/hd_plan_inputs.h"
#include "ui/hd_services_plan.h"
#include "ui/page_ask.h"
#include "ui/page_context.h"
#include "ui/status_port.h"

namespace mister::ui {
namespace {

using RowKind = app::hd::PageDescription::RowKind;
using app::ServiceSwitch;
using app::SwitchValue;

enum class Slot : std::uint8_t { Clock, TimeSet, Zone, Detect, Chip, Service, Count };

infra::OptRef<const app::HostVitals> vitals_of(const PageContext& ctx) {
    if (!ctx.status_port)
        return std::nullopt;
    const std::optional<app::HostVitals>& vitals = ctx.status_port->vitals();
    if (!vitals)
        return std::nullopt;
    return infra::OptRef<const app::HostVitals>{*vitals};
}

std::string_view unknown_words(const PageContext& ctx) {
    return ctx.status_port ? "Checking..." : "Not available";
}

std::string_view source_words(os::TimeSource source) {
    switch (source) {
        case os::TimeSource::NotSet:
            return "Not set";
        case os::TimeSource::ClockChip:
            return "From the clock chip";
        case os::TimeSource::Network:
            return "From the network";
    }
    return {};
}

ConnectCell clock_cell(const PageContext& ctx) {
    ConnectCell out{};
    const infra::OptRef<const app::HostVitals> vitals = vitals_of(ctx);
    const std::string_view hh_mm = ctx.status.clock_hh_mm();
    if (!vitals || hh_mm.empty()) {
        (void)out.assign(unknown_words(ctx));
    } else if (vitals->time.source == os::TimeSource::NotSet) {
        (void)out.assign("Not set");
    } else {
        (void)out.assign(hh_mm);
    }
    return out;
}

}

HdDateTimePlan::HdDateTimePlan(const HdPlanInputs& in) : ConnectSlotPlan(named_rows<Slot>()) {
    TASTY_SEAT_BODY(HdDateTimePlan);
    if (!push_ask(in.at.ctx.ui_requests, app::UiRequest::ReadServices{}))
        host_refusals_.add();
}

PageId HdDateTimePlan::id() const {
    TASTY_SEAT_BODY(HdDateTimePlan);
    return PageId::HdDateTime;
}

std::string_view HdDateTimePlan::title() const {
    TASTY_SEAT_BODY(HdDateTimePlan);
    return "Date & time";
}

void HdDateTimePlan::refresh(PageCall&) {
    TASTY_SEAT_BODY(HdDateTimePlan);
}

app::StatusDemand HdDateTimePlan::status_demand() const {
    TASTY_SEAT_BODY(HdDateTimePlan);
    return app::StatusDemand::vitals();
}

infra::Tally HdDateTimePlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdDateTimePlan);
    return host_refusals_.sum(ConnectSlotPlan::refusals());
}

Footnote HdDateTimePlan::row_footnote(RowIndex, const PageView& at) const {
    TASTY_SEAT_BODY(HdDateTimePlan);
    Footnote note{};
    if (!at.ctx.status_port)
        return note;
    const std::optional<app::Event::HostEdited> edit = at.ctx.status_port->answer_to(sent_);
    if (!edit
        || edit->edit != app::HostEdit::Switch
        || edit->which != ServiceSwitch::DetectTimeZone) {
        return note;
    }
    if (edit->verdict == app::HostEditVerdict::Written
        || edit->verdict == app::HostEditVerdict::Unchanged) {
        return note;
    }
    (void)note.banner.assign("Detect time zone: ");
    (void)note.banner.append(host_edit_words(edit->edit, edit->verdict));
    return note;
}

bool HdDateTimePlan::slot_shown(SlotId slot, const PageView& at) const {
    TASTY_SEAT_BODY(HdDateTimePlan);
    if (slot.is(Slot::Detect))
        return switch_value(at.ctx, ServiceSwitch::DetectTimeZone).has_value();
    return true;
}

app::hd::PageDescription::Row HdDateTimePlan::slot_describe(SlotId slot, const PageView& at) const {
    TASTY_SEAT_BODY(HdDateTimePlan);
    const infra::OptRef<const app::HostVitals> vitals = vitals_of(at.ctx);
    const std::string_view unknown = unknown_words(at.ctx);
    switch (slot.named<Slot>()) {
        case Slot::Clock:
            return connect_row(RowKind::Value, "Clock", clock_cell(at.ctx).view());
        case Slot::TimeSet:
            return connect_row(
                RowKind::Value,
                "Time is set",
                vitals ? source_words(vitals->time.source) : unknown
            );
        case Slot::Zone: {
            app::hd::PageDescription::Row row = connect_row(
                RowKind::Submenu,
                "Time zone",
                vitals ? (vitals->time.zone_set ? "Set" : "Not set") : unknown
            );
            row.icon = app::hd::IconId::Clock;
            return row;
        }
        case Slot::Detect: {
            const bool on = switch_value(at.ctx, ServiceSwitch::DetectTimeZone) == SwitchValue::On;
            app::hd::PageDescription::Row row = connect_row(
                RowKind::Toggle,
                "Detect time zone",
                on ? "On" : "Off"
            );
            row.marks = app::hd::RowMarks{}.with(app::hd::RowMarks::Mark::Reboot);
            if (on)
                row.fill = infra::Percent::kFull;
            return row;
        }
        case Slot::Chip:
            return connect_row(
                RowKind::Value,
                "Clock chip",
                vitals ? (vitals->time.clock_chip ? "Present" : "None") : unknown
            );
        case Slot::Service:
        case Slot::Count:
            break;
    }
    return connect_row(
        RowKind::Value,
        "Network time service",
        vitals ? (vitals->time.time_service ? "Running" : "Not running") : unknown
    );
}

Transition HdDateTimePlan::slot_select(SlotId slot, PageCall& at) {
    TASTY_SEAT_BODY(HdDateTimePlan);
    switch (slot.named<Slot>()) {
        case Slot::Zone:
            return Transition::push(PageId::HdTimeZonePick);
        case Slot::Detect: {
            const std::optional<SwitchValue> current = switch_value(
                at.ctx,
                ServiceSwitch::DetectTimeZone
            );
            if (!current)
                return Transition{};
            const app::UiRequest::SetServiceSwitch request{
                .which = ServiceSwitch::DetectTimeZone,
                .value = *current == SwitchValue::On ? SwitchValue::Off : SwitchValue::On
            };
            const proto::CorrelationTag tag = push_tagged_ask(at.ctx.ui_requests, request);
            if (tag) {
                sent_ = tag;
            } else {
                host_refusals_.add();
            }
            return Transition{};
        }
        case Slot::Clock:
        case Slot::TimeSet:
        case Slot::Chip:
        case Slot::Service:
        case Slot::Count:
            break;
    }
    return Transition{};
}

}
