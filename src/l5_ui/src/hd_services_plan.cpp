// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_services_plan.h"

#include <array>
#include <cstdint>
#include <span>

#include "app/hd/row_marks.h"
#include "app/host_vitals.h"
#include "app/ui_request.h"
#include "infra/percent.h"
#include "svc/connect/bt_presence.h"
#include "svc/connect/wifi_presence.h"
#include "ui/connect_text.h"
#include "ui/hd_plan_inputs.h"
#include "ui/page_ask.h"
#include "ui/page_context.h"
#include "ui/slot_range.h"
#include "ui/status_port.h"

namespace mister::ui {
namespace {

using app::ServiceSwitch;
using app::SwitchValue;
using app::SwitchValues;
using RowKind = app::hd::PageDescription::RowKind;

constexpr std::array<std::string_view, 2> kSshOffBody{
    "Only key logins will work over SSH.",
    "Takes effect after a reboot."
};
constexpr std::array<std::string_view, 2> kFtpOffBody{
    "FTP clients can no longer connect.",
    "Takes effect after a reboot."
};
constexpr std::array<std::string_view, 2> kYesNo{"Yes", "No"};
constexpr RowIndex kYes = RowIndex::truncating(0);
constexpr RowIndex kOnNo = RowIndex::truncating(1);

struct NetworkSwitch {
    ServiceSwitch which;
    std::string_view label;
    std::string_view guard_title{};
    std::span<const std::string_view> guard_body{};
};

constexpr std::array<NetworkSwitch, 6> kNetworkSwitches{{
    {.which = ServiceSwitch::SshPasswordLogin,
     .label = "SSH password login",
     .guard_title = "Turn off SSH password login?",
     .guard_body = kSshOffBody},
    {.which = ServiceSwitch::SshForwarding, .label = "SSH forwarding"},
    {.which = ServiceSwitch::Ftp,
     .label = "FTP",
     .guard_title = "Turn off FTP?",
     .guard_body = kFtpOffBody},
    {.which = ServiceSwitch::FtpAnyUser, .label = "FTP any user"},
    {.which = ServiceSwitch::FtpDropPrivileges, .label = "FTP drop privileges"},
    {.which = ServiceSwitch::FileSharing, .label = "File sharing"},
}};

constexpr SlotRange kServiceSlots = SlotRange::table(RowCount::truncating(kNetworkSwitches.size()));

constexpr SlotRange kNoteSlot = SlotRange::after(kServiceSlots, kOneRow);

enum class Daemon : std::uint8_t { Bluetooth, Wifi, Time };

struct BackgroundRow {
    Daemon daemon;
    std::string_view label;
};

constexpr std::array<BackgroundRow, 3> kBackground{{
    {.daemon = Daemon::Bluetooth, .label = "Bluetooth"},
    {.daemon = Daemon::Wifi, .label = "Wi-Fi"},
    {.daemon = Daemon::Time, .label = "Network time"},
}};
constexpr SlotRange kBackgroundHeader = SlotRange::after(kNoteSlot, kOneRow);
constexpr SlotRange kBackgroundSlots = SlotRange::after(
    kBackgroundHeader,
    RowCount::truncating(kBackground.size())
);
constexpr std::string_view kRunning = "Running";
constexpr std::string_view kNotRunning = "Not running";
constexpr std::string_view kChecking = "Checking...";

constexpr std::array<SwitchValue, 5> kCycle{
    SwitchValue::Stock,
    SwitchValue::On,
    SwitchValue::LanOnly,
    SwitchValue::Limited,
    SwitchValue::Off
};
constexpr SwitchValues kOffOn = SwitchValues::of({SwitchValue::Off, SwitchValue::On});

std::string_view value_words(ServiceSwitch which, SwitchValue value) {
    switch (value) {
        case SwitchValue::Off:
            return "Off";
        case SwitchValue::On:
            return "On";
        case SwitchValue::Stock:
            return which == ServiceSwitch::SshForwarding ? "Allowed" : "On";
        case SwitchValue::Limited:
            return "Limited";
        case SwitchValue::LanOnly:
            return "LAN only";
        case SwitchValue::kCount:
            break;
    }
    return {};
}

std::optional<SwitchValue> next_value(ServiceSwitch which, SwitchValue current) {
    const SwitchValues allowed = app::switch_info(which).allowed;
    std::size_t at = 0;
    for (std::size_t i = 0; i < kCycle.size(); ++i) {
        if (kCycle[i] == current)
            at = i;
    }
    for (std::size_t step = 1; step <= kCycle.size(); ++step) {
        const SwitchValue candidate = kCycle[(at + step) % kCycle.size()];
        if (candidate != current && allowed.contains(candidate))
            return candidate;
    }
    return std::nullopt;
}

std::string_view daemon_words(const PageContext& ctx, const ConnectViews& views, Daemon daemon) {
    switch (daemon) {
        case Daemon::Bluetooth:
            if (!views.bt)
                return kChecking;
            switch (views.bt->presence) {
                case svc::connect::BtPresence::NoBus:
                case svc::connect::BtPresence::NoDaemon:
                    return kNotRunning;
                case svc::connect::BtPresence::NoAdapter:
                case svc::connect::BtPresence::Off:
                case svc::connect::BtPresence::Ready:
                    return kRunning;
            }
            break;
        case Daemon::Wifi:
            if (!views.wifi)
                return kChecking;
            switch (views.wifi->presence) {
                case svc::connect::WifiPresence::NoAdapter:
                    return "No adapter";
                case svc::connect::WifiPresence::NoSupplicant:
                    return kNotRunning;
                case svc::connect::WifiPresence::Ready:
                    return kRunning;
            }
            break;
        case Daemon::Time: {
            if (!ctx.status_port)
                return "Not available";
            const std::optional<app::HostVitals>& vitals = ctx.status_port->vitals();
            if (!vitals)
                return kChecking;
            return vitals->time.time_service ? kRunning : kNotRunning;
        }
    }
    return {};
}

const NetworkSwitch* entry_of(ServiceSwitch which) {
    for (const NetworkSwitch& entry : kNetworkSwitches) {
        if (entry.which == which)
            return &entry;
    }
    return nullptr;
}

}

std::string_view host_edit_words(app::HostEdit edit, app::HostEditVerdict verdict) noexcept {
    switch (verdict) {
        case app::HostEditVerdict::Written:
            return "Saved";
        case app::HostEditVerdict::Unchanged:
            return "Already set";
        case app::HostEditVerdict::RefusedAbsent:
            switch (edit) {
                case app::HostEdit::Switch:
                    return "This image has no such switch";
                case app::HostEdit::TimeZone:
                    return "This image has no such time zone";
                case app::HostEdit::StorageDevice:
                    return "No such drive";
            }
            break;
        case app::HostEditVerdict::RefusedValue:
            return "That value is not allowed";
        case app::HostEditVerdict::WriteFailed:
            return "Could not write the file";
        case app::HostEditVerdict::kCount:
            break;
    }
    return {};
}

std::optional<app::SwitchValue> switch_value(const PageContext& ctx, app::ServiceSwitch which) {
    if (!ctx.status_port)
        return std::nullopt;
    const std::optional<app::ServicesView>& view = ctx.status_port->services();
    if (!view)
        return std::nullopt;
    return view->of(which).value;
}

HdServicesPlan::HdServicesPlan(const HdPlanInputs& in) : ConnectSlotPlan(kBackgroundSlots.total()) {
    TASTY_SEAT_BODY(HdServicesPlan);
    read_(in.at);
}

PageId HdServicesPlan::id() const {
    TASTY_SEAT_BODY(HdServicesPlan);
    return PageId::HdServices;
}

std::string_view HdServicesPlan::title() const {
    TASTY_SEAT_BODY(HdServicesPlan);
    return "Services";
}

void HdServicesPlan::refresh(PageCall&) {
    TASTY_SEAT_BODY(HdServicesPlan);
}

app::StatusDemand HdServicesPlan::status_demand() const {
    TASTY_SEAT_BODY(HdServicesPlan);
    return app::StatusDemand::vitals();
}

infra::Tally HdServicesPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdServicesPlan);
    return host_refusals_.sum(ConnectSlotPlan::refusals());
}

Footnote HdServicesPlan::row_footnote(RowIndex, const PageView& at) const {
    TASTY_SEAT_BODY(HdServicesPlan);
    Footnote note{};
    if (!at.ctx.status_port)
        return note;
    const std::optional<app::Event::HostEdited> edit = at.ctx.status_port->answer_to(sent_);
    if (!edit || edit->edit != app::HostEdit::Switch)
        return note;
    if (edit->verdict == app::HostEditVerdict::Written
        || edit->verdict == app::HostEditVerdict::Unchanged) {
        return note;
    }
    if (const NetworkSwitch* entry = entry_of(edit->which)) {
        (void)note.banner.assign(entry->label);
        (void)note.banner.append(": ");
        (void)note.banner.append(host_edit_words(edit->edit, edit->verdict));
    }
    return note;
}

std::optional<app::ServiceSwitch> HdServicesPlan::switch_of(SlotId slot) const noexcept {
    const std::optional<std::size_t> at = kServiceSlots.subscript_of(slot);
    if (!at)
        return std::nullopt;
    return kNetworkSwitches[*at].which;
}

bool HdServicesPlan::slot_shown(SlotId slot, const PageView& at) const {
    TASTY_SEAT_BODY(HdServicesPlan);
    if (const std::optional<ServiceSwitch> which = switch_of(slot))
        return switch_value(at.ctx, *which).has_value();
    if (!kNoteSlot.contains(slot))
        return true;
    for (const NetworkSwitch& entry : kNetworkSwitches) {
        if (switch_value(at.ctx, entry.which))
            return false;
    }
    return true;
}

app::hd::PageDescription::Row HdServicesPlan::slot_describe(SlotId slot, const PageView& at) const {
    TASTY_SEAT_BODY(HdServicesPlan);
    if (kBackgroundHeader.contains(slot))
        return connect_row(RowKind::Header, "Background services");
    if (const std::optional<std::size_t> index = kBackgroundSlots.subscript_of(slot)) {
        const BackgroundRow& entry = kBackground[*index];
        return connect_row(
            RowKind::Value,
            entry.label,
            daemon_words(at.ctx, views(at), entry.daemon)
        );
    }
    const std::optional<ServiceSwitch> which = switch_of(slot);
    if (!which) {
        std::string_view note = "None on this image";
        if (!at.ctx.status_port) {
            note = "Not available";
        } else if (!at.ctx.status_port->services()) {
            note = "Checking...";
        }
        return connect_row(RowKind::Value, "Services", note);
    }
    const NetworkSwitch& entry = *entry_of(*which);
    const std::optional<SwitchValue> value = switch_value(at.ctx, *which);
    const bool two_state = app::switch_info(*which).allowed == kOffOn;
    app::hd::PageDescription::Row row = connect_row(
        two_state ? RowKind::Toggle : RowKind::Value,
        entry.label,
        value ? value_words(*which, *value) : std::string_view{}
    );
    row.marks = app::hd::RowMarks{}.with(app::hd::RowMarks::Mark::Reboot);
    if (two_state && value == SwitchValue::On)
        row.fill = infra::Percent::kFull;
    return row;
}

Transition HdServicesPlan::slot_select(SlotId slot, PageCall& at) {
    TASTY_SEAT_BODY(HdServicesPlan);
    const std::optional<ServiceSwitch> which = switch_of(slot);
    if (!which)
        return Transition{};
    const std::optional<SwitchValue> current = switch_value(at.ctx, *which);
    if (!current)
        return Transition{};
    const std::optional<SwitchValue> next = next_value(*which, *current);
    if (!next)
        return Transition{};
    const NetworkSwitch& entry = *entry_of(*which);
    if (*next == SwitchValue::Off && !entry.guard_title.empty()) {
        asked_which_ = *which;
        asked_value_ = *next;
        return ask(slot, entry.guard_title, entry.guard_body, kYesNo, kOnNo, false, at);
    }
    (void)write_(*which, *next, at);
    return Transition{};
}

Transition HdServicesPlan::slot_confirmed(SlotId slot, RowIndex choice, PageCall& at) {
    TASTY_SEAT_BODY(HdServicesPlan);
    (void)slot;
    if (choice == kYes && asked_which_ != ServiceSwitch::kCount)
        (void)write_(asked_which_, asked_value_, at);
    asked_which_ = ServiceSwitch::kCount;
    return Transition::pop();
}

bool HdServicesPlan::write_(ServiceSwitch which, SwitchValue value, PageCall& at) {
    const app::UiRequest::SetServiceSwitch request{.which = which, .value = value};
    const proto::CorrelationTag tag = push_tagged_ask(at.ctx.ui_requests, request);
    if (!tag) {
        host_refusals_.add();
        return false;
    }
    sent_ = tag;
    return true;
}

void HdServicesPlan::read_(PageCall& at) {
    if (!push_ask(at.ctx.ui_requests, app::UiRequest::ReadServices{}))
        host_refusals_.add();
}

}
