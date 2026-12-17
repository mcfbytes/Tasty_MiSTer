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
#include "proto/conf_str.h"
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

HdStatusPlan::HdStatusPlan(const HdPlanInputs& in) : ctx_(in.ctx), wait_(in.ctx.clock) {
    TASTY_SEAT_BODY(HdStatusPlan);
    (void)core_name_.assign(in.items.core_name());
    for (const RowIndex at : ui::rows(named_rows<Slot>()))
        slots_.emplace_back(static_cast<IHdSlots&>(*this), SlotId::at(at));
    for (HdSlotRow& row : slots_)
        refs_.emplace_back(row);
}

PageId HdStatusPlan::id() const {
    TASTY_SEAT_BODY(HdStatusPlan);
    return PageId::HdStatus;
}

std::string_view HdStatusPlan::title() const {
    TASTY_SEAT_BODY(HdStatusPlan);
    return "Status";
}

std::span<const std::reference_wrapper<IRow>> HdStatusPlan::rows() const {
    TASTY_SEAT_BODY(HdStatusPlan);
    return refs_;
}

void HdStatusPlan::refresh(const SystemFacts& facts, const SessionFacts& session) {
    TASTY_SEAT_BODY(HdStatusPlan);
    (void)facts;
    (void)session;
}

app::StatusDemand HdStatusPlan::status_demand() const {
    TASTY_SEAT_BODY(HdStatusPlan);
    return app::StatusDemand::vitals();
}

bool HdStatusPlan::slot_shown(SlotId slot) const {
    TASTY_SEAT_BODY(HdStatusPlan);
    if (slot.is(Slot::Core))
        return ctx_.session.core_loaded && !ctx_.session.front_end;
    return true;
}

Row HdStatusPlan::slot_describe(SlotId slot) const {
    TASTY_SEAT_BODY(HdStatusPlan);
    switch (slot.named<Slot>()) {
        case Slot::Network:
            return network_row_();
        case Slot::Controllers:
            return controllers_row_();
        case Slot::Storage:
            return storage_row_();
        case Slot::System:
            return system_row_();
        case Slot::Video:
            return row_of(RowKind::Submenu, {.label = "Video output", .icon = IconId::Picture});
        case Slot::Sound:
            return row_of(RowKind::Submenu, {.label = "Sound", .icon = IconId::Sound});
        case Slot::Core:
            return core_row_();
        case Slot::DateTime:
            return date_time_row_();
        case Slot::Ini:
        case Slot::Count:
            break;
    }
    return ini_row_();
}

Transition HdStatusPlan::slot_select(SlotId slot) {
    TASTY_SEAT_BODY(HdStatusPlan);
    switch (slot.named<Slot>()) {
        case Slot::Network:
            return Transition::push(PageId::HdStatusPane, PageArg{StatusPane::NetworkStatus});
        case Slot::Controllers:
            if (ctx_.controllers)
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

Row HdStatusPlan::network_row_() const {
    const bool wired_up = ctx_.connect.has_value();
    const std::optional<svc::connect::NetView> none{};
    const std::optional<svc::connect::NetView>& net = wired_up ? ctx_.connect->views().net : none;
    if (!net)
        return row_of(
            RowKind::Submenu,
            {.label = "Network", .value = wait_.word(wired_up), .icon = IconId::Network}
        );

    const IconId state = net_icon(ctx_.connect->views());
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

Row HdStatusPlan::controllers_row_() const {
    const IconId bt = ctx_.connect ? bt_icon(ctx_.connect->views()) : IconId::None;
    std::optional<std::size_t> connected{};
    if (ctx_.controllers && ctx_.controllers->roster()) {
        connected = ctx_.controllers->roster()->listed().size();
    } else if (ctx_.connect && ctx_.connect->views().devices) {
        std::size_t paired_on = 0;
        for (const std::optional<svc::connect::BtDeviceViewRow>& dev :
             ctx_.connect->views().devices->rows)
            if (dev && dev->connected)
                ++paired_on;
        connected = paired_on;
    }
    std::string value;
    if (!connected) {
        value = std::string{wait_.word(ctx_.controllers || ctx_.connect)};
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

Row HdStatusPlan::storage_row_() const {

    std::optional<proto::FileSize> room{};
    IconId drive = ctx_.sys.storage_usb ? IconId::UsbDrive : IconId::SdCard;
    std::string value{wait_.word(ctx_.status_port.has_value())};
    if (ctx_.status_port && ctx_.status_port->vitals()) {
        room = ctx_.sys.avail;
        value.clear();
        for (const std::optional<app::VitalsMount>& m : ctx_.status_port->vitals()->mounts) {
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

Row HdStatusPlan::system_row_() const {
    std::string value{ctx_.sys.version.view()};
    const std::optional<app::HostVitals> none{};
    const std::optional<app::HostVitals>& vitals = ctx_.status_port ? ctx_.status_port->vitals()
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

Row HdStatusPlan::date_time_row_() const {
    const std::optional<app::HostVitals> none{};
    const std::optional<app::HostVitals>& vitals = ctx_.status_port ? ctx_.status_port->vitals()
                                                                    : none;
    if (!vitals)
        return row_of(
            RowKind::Submenu,
            {.label = "Date & time",
             .value = wait_.word(ctx_.status_port.has_value()),
             .icon = IconId::Clock}
        );
    if (vitals->time.source == os::TimeSource::NotSet)
        return row_of(
            RowKind::Submenu,
            {.label = "Date & time", .value = kNoClock, .icon = IconId::Clock}
        );

    std::string value{ctx_.status.clock_hh_mm()};
    value += vitals->time.zone_set ? kZoneSet : kZoneNotSet;
    return row_of(
        RowKind::Submenu,
        {.label = "Date & time", .value = value, .icon = IconId::Clock}
    );
}

Row HdStatusPlan::ini_row_() const {
    const app::IniProblems* held = ctx_.status_port ? ctx_.status_port->ini_problems() : nullptr;
    if (held == nullptr)
        return row_of(
            RowKind::Submenu,
            {.label = "INI problems",
             .value = wait_.word(ctx_.status_port.has_value()),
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
