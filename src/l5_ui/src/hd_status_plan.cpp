// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_status_plan.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "app/hd/icon_id.h"
#include "infra/decimal_text.h"
#include "infra/opt_ref.h"
#include "os/mount_row.h"
#include "os/time_facts.h"
#include "proto/item_table.h"
#include "ui/connect_port.h"
#include "ui/controller_port.h"
#include "ui/connect_text.h"
#include "ui/free_space.h"
#include "ui/hd_plan_inputs.h"
#include "ui/page_context.h"
#include "ui/status_pane.h"
#include "ui/status_port.h"

namespace mister::ui {
namespace {

using app::hd::IconId;
using Row = app::hd::PageDescription::Row;
using RowKind = app::hd::PageDescription::RowKind;

enum class Slot : std::uint8_t {
    Network,
    Controllers,
    Storage,
    System,
    Video,
    Sound,
    Core,
    DateTime,
    Ini,
    Count,
};

constexpr std::string_view kNotConnected = "Not connected";
constexpr std::string_view kNoClock = "Time not set";
constexpr std::string_view kZoneSet = ", zone Set";
constexpr std::string_view kZoneNotSet = ", zone Not set";
constexpr std::string_view kFree = " free";
constexpr std::string_view kConnected = " connected";
constexpr std::string_view kNoneConnected = "None connected";
constexpr std::string_view kNotProbed = "Free space not probed";
constexpr std::string_view kUptimeUp = " up ";
constexpr std::string_view kNoProblems = "None";
constexpr std::string_view kNotReadable = "Not readable";

struct RowFace {
    std::string_view label;
    std::string_view value{};
    IconId icon = IconId::None;
    IconId value_icon = IconId::None;
};

Row row_of(RowKind kind, const RowFace& face) {
    Row row = connect_row(kind, face.label, face.value);
    row.icon = face.icon;
    row.value_icon = face.value_icon;
    return row;
}

}

HdStatusPlan::HdStatusPlan(const HdPlanInputs& in) : wait_(in.at.ctx.clock) {
    TASTY_SEAT_BODY(HdStatusPlan);
    (void)core_name_.assign(in.at.menu.items.core_name());
}

PageId HdStatusPlan::id() const {
    TASTY_SEAT_BODY(HdStatusPlan);
    return PageId::HdStatus;
}

std::string_view HdStatusPlan::title() const {
    TASTY_SEAT_BODY(HdStatusPlan);
    return "Status";
}

RowCount HdStatusPlan::row_count() const {
    TASTY_SEAT_BODY(HdStatusPlan);
    return named_rows<Slot>();
}

void HdStatusPlan::refresh(PageCall&) {
    TASTY_SEAT_BODY(HdStatusPlan);
}

app::StatusDemand HdStatusPlan::status_demand() const {
    TASTY_SEAT_BODY(HdStatusPlan);
    return app::StatusDemand::vitals();
}

bool HdStatusPlan::row_shown(RowIndex i, const PageView& at) const {
    TASTY_SEAT_BODY(HdStatusPlan);
    if (!row_count().contains(i))
        return false;
    const SlotId slot = SlotId::at(i);
    if (slot.is(Slot::Core))
        return at.ctx.session.core_loaded && !at.ctx.session.front_end;
    return true;
}

Row HdStatusPlan::row_describe(RowIndex i, const PageView& at) const {
    TASTY_SEAT_BODY(HdStatusPlan);
    if (!row_count().contains(i))
        return Row{};
    const SlotId slot = SlotId::at(i);
    switch (slot.named<Slot>()) {
        case Slot::Network:
            return network_row_(at);
        case Slot::Controllers:
            return controllers_row_(at);
        case Slot::Storage:
            return storage_row_(at);
        case Slot::System:
            return system_row_(at);
        case Slot::Video:
            return row_of(RowKind::Submenu, {.label = "Video output", .icon = IconId::Picture});
        case Slot::Sound:
            return row_of(RowKind::Submenu, {.label = "Sound", .icon = IconId::Sound});
        case Slot::Core:
            return core_row_();
        case Slot::DateTime:
            return date_time_row_(at);
        case Slot::Ini:
        case Slot::Count:
            break;
    }
    return ini_row_(at);
}

Transition HdStatusPlan::row_select(RowIndex i, PageCall& at) {
    TASTY_SEAT_BODY(HdStatusPlan);
    if (!row_count().contains(i))
        return Transition{};
    const SlotId slot = SlotId::at(i);
    switch (slot.named<Slot>()) {
        case Slot::Network:
            return Transition::push(PageId::HdStatusPane, PageArg{StatusPane::NetworkStatus});
        case Slot::Controllers:
            if (at.ctx.controllers)
                return Transition::push(PageId::HdControllerDevices);
            return Transition::push(PageId::HdControllers);
        case Slot::Storage:
            return Transition::push(PageId::HdStatusPane, PageArg{StatusPane::Drives});
        case Slot::System:
            return Transition::push(PageId::HdStatusPane, PageArg{StatusPane::System});
        case Slot::Video:
            return Transition::push(PageId::HdStatusPane, PageArg{StatusPane::VideoOutput});
        case Slot::Sound:
            return Transition::push(PageId::HdStatusPane, PageArg{StatusPane::Sound});
        case Slot::Core:
            return Transition::push(PageId::HdCoreAbout);
        case Slot::DateTime:
            return Transition::push(PageId::HdDateTime);
        case Slot::Ini:
        case Slot::Count:
            break;
    }
    return Transition::push(PageId::HdStatusPane, PageArg{StatusPane::IniProblems});
}

Row HdStatusPlan::network_row_(const PageView& at) const {
    const std::optional<svc::connect::NetView>& net = at.ctx.connect.views().net;
    if (!net)
        return row_of(
            RowKind::Submenu,
            {.label = "Network", .value = wait_.word(true, at.ctx.clock), .icon = IconId::Network}
        );

    const IconId state = net_icon(at.ctx.connect.views());
    if (!net->summary.lan_address)
        return row_of(
            RowKind::Submenu,
            {.label = "Network",
             .value = kNotConnected,
             .icon = IconId::Network,
             .value_icon = state}
        );
    return row_of(
        RowKind::Submenu,
        {.label = "Network",
         .value = net->summary.lan_address->text().view(),
         .icon = IconId::Network,
         .value_icon = state}
    );
}

Row HdStatusPlan::controllers_row_(const PageView& at) const {
    const IconId bt = bt_icon(at.ctx.connect.views());
    std::optional<std::size_t> connected{};
    if (at.ctx.controllers && at.ctx.controllers->roster()) {
        connected = at.ctx.controllers->roster()->listed().size();
    } else if (at.ctx.connect.views().devices) {
        std::size_t paired_on = 0;
        for (const std::optional<svc::connect::BtDeviceViewRow>& dev :
             at.ctx.connect.views().devices->rows)
            if (dev && dev->connected)
                ++paired_on;
        connected = paired_on;
    }
    std::string value;
    if (!connected) {
        value = std::string{wait_.word(true, at.ctx.clock)};
    } else if (*connected == 0) {
        value = std::string{kNoneConnected};
    } else {
        value = std::string{infra::DecimalText{*connected}.view()};
        value += kConnected;
    }
    return row_of(
        RowKind::Submenu,
        {.label = "Controllers", .value = value, .icon = IconId::Controller, .value_icon = bt}
    );
}

Row HdStatusPlan::storage_row_(const PageView& at) const {

    std::optional<proto::FileSize> room{};
    IconId drive = at.ctx.sys.storage_usb ? IconId::UsbDrive : IconId::SdCard;
    std::string value{wait_.word(at.ctx.status_port.has_value(), at.ctx.clock)};
    if (at.ctx.status_port && at.ctx.status_port->vitals()) {
        room = at.ctx.sys.avail;
        value.clear();
        for (const std::optional<app::VitalsMount>& m : at.ctx.status_port->vitals()->mounts) {
            if (!m || !m->holds_games)
                continue;
            if (m->row.kind == os::MountKind::NetworkShare)
                drive = IconId::NetShare;
            room = m->space ? std::optional<proto::FileSize>{m->space->free} : std::nullopt;
            if (!room)
                value = std::string{kNotProbed};
            break;
        }
    }
    if (room) {
        value = format_free_space(*room, FreeSpaceStyle::Hd);
        value += kFree;
    }
    return row_of(
        RowKind::Submenu,
        {.label = "Storage", .value = value, .icon = IconId::Storage, .value_icon = drive}
    );
}

Row HdStatusPlan::system_row_(const PageView& at) const {
    std::string value{at.ctx.sys.version.view()};
    const std::optional<app::HostVitals> none{};
    const std::optional<app::HostVitals>& vitals = at.ctx.status_port ? at.ctx.status_port->vitals()
                                                                      : none;
    if (vitals && vitals->uptime) {
        value += kUptimeUp;
        value += status_span_text(vitals->uptime->since_boot());
    }
    return row_of(RowKind::Submenu, {.label = "System", .value = value, .icon = IconId::System});
}

Row HdStatusPlan::core_row_() const {
    return row_of(
        RowKind::Submenu,
        {.label = "Loaded core", .value = core_name_.view(), .icon = IconId::Cores}
    );
}

Row HdStatusPlan::date_time_row_(const PageView& at) const {
    const std::optional<app::HostVitals> none{};
    const std::optional<app::HostVitals>& vitals = at.ctx.status_port ? at.ctx.status_port->vitals()
                                                                      : none;
    if (!vitals)
        return row_of(
            RowKind::Submenu,
            {.label = "Date & time",
             .value = wait_.word(at.ctx.status_port.has_value(), at.ctx.clock),
             .icon = IconId::Clock}
        );
    if (vitals->time.source == os::TimeSource::NotSet)
        return row_of(
            RowKind::Submenu,
            {.label = "Date & time", .value = kNoClock, .icon = IconId::Clock}
        );

    std::string value{at.ctx.status.clock_hh_mm()};
    value += vitals->time.zone_set ? kZoneSet : kZoneNotSet;
    return row_of(
        RowKind::Submenu,
        {.label = "Date & time", .value = value, .icon = IconId::Clock}
    );
}

Row HdStatusPlan::ini_row_(const PageView& at) const {
    const app::IniProblems* held = at.ctx.status_port ? at.ctx.status_port->ini_problems()
                                                      : nullptr;
    if (held == nullptr)
        return row_of(
            RowKind::Submenu,
            {.label = "INI problems",
             .value = wait_.word(at.ctx.status_port.has_value(), at.ctx.clock),
             .icon = IconId::Settings}
        );
    std::string value = held->none() ? std::string{kNoProblems}
                                     : std::string{held->total_text().view()};
    if (held->unreadable)
        value = std::string{kNotReadable};
    return row_of(
        RowKind::Submenu,
        {.label = "INI problems", .value = value, .icon = IconId::Settings}
    );
}

}
