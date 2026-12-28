// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/input/roster_publisher.h"

#include <linux/input.h>

#include <cstddef>
#include <cstdint>
#include <optional>

#include "app/input/roster_entry.h"
#include "infra/ascii.h"
#include "infra/prelude.h"
#include "os/connect/bt_addr.h"
#include "svc/input/axis_cal.h"
#include "svc/input/device_facts.h"
#include "svc/input/device_identity.h"
#include "svc/input/input_device.h"
#include "svc/input/input_rules_cell.h"
#include "svc/input/input_service.h"
#include "svc/input/player_slots.h"
#include "svc/input/quirk_id.h"

namespace mister::app::input {

namespace {

bool has_abs_axis(const svc::input::InputDevice& d) noexcept {
    constexpr std::uint16_t kAxisCodes{svc::input::kAxisCount};
    for (std::uint16_t c = 0; c < kAxisCodes; ++c) {
        const svc::input::AxisCal& cal = d.axis(svc::EvdevCode{c});
        if (cal.spans())
            return true;
    }
    return false;
}

DeviceKind kind_of(const svc::input::InputDevice& d) noexcept {
    switch (d.quirk()) {
        case svc::input::QuirkId::Mssp:
        case svc::input::QuirkId::DialOverlay:
            return DeviceKind::Spinner;
        case svc::input::QuirkId::LightGun:
        case svc::input::QuirkId::OpenFire:
        case svc::input::QuirkId::Wiimote:
        case svc::input::QuirkId::TouchGun:
        case svc::input::QuirkId::LightGunCrt:
        case svc::input::QuirkId::LightGunMouse:
            return DeviceKind::LightGun;
        case svc::input::QuirkId::Wheel:
            return DeviceKind::Wheel;
        case svc::input::QuirkId::AtariVcs:
        case svc::input::QuirkId::Ds3:
        case svc::input::QuirkId::Ds4:
        case svc::input::QuirkId::Ds4Touch:
            return DeviceKind::Gamepad;
        case svc::input::QuirkId::Jamma:
        case svc::input::QuirkId::Jamma2:
        case svc::input::QuirkId::DialPad:
        case svc::input::QuirkId::MadCatz360:
            return DeviceKind::FightStick;
        case svc::input::QuirkId::Shift:
        case svc::input::QuirkId::JoyConLeft:
        case svc::input::QuirkId::JoyConRight:
            return DeviceKind::Gamepad;
        case svc::input::QuirkId::None:
        case svc::input::QuirkId::Count:
            break;
    }
    if (d.is_mouse())
        return DeviceKind::Mouse;
    if (!has_abs_axis(d))
        return DeviceKind::Keyboard;
    if (infra::icontains(d.identity().name, "arcade"))
        return DeviceKind::FightStick;
    return DeviceKind::Gamepad;
}

DeviceBus bus_of(const svc::input::DeviceFacts& f) noexcept {
    if (f.id.bustype == BUS_BLUETOOTH || svc::input::bt_idle_eligible(f)) {
        return DeviceBus::Bluetooth;
    }
    if (f.id.bustype == BUS_USB)
        return DeviceBus::Usb;
    return DeviceBus::Other;
}

void fill_entry(
    RosterEntry& e,
    const svc::input::InputDevice& d,
    svc::DeviceSlot slot,
    std::optional<svc::PlayerIndex> player,
    const svc::input::KeyList& unique
) noexcept {
    const svc::input::DeviceIdentity& id = d.identity();
    e.key = svc::input::PlayerSlots::hash_of(id);
    e.slot = slot;
    e.kind = kind_of(d);
    e.bus = bus_of(d.facts());
    e.map = d.map_origin();
    e.rumble = d.has_rumble();
    e.vid = id.vid;
    e.pid = id.pid;
    e.player = player;
    if (svc::input::bt_idle_eligible(d.facts())) {
        const Ex<os::connect::BtAddr> addr = os::connect::BtAddr::parse(d.mac());
        if (addr)
            e.addr = *addr;
    }
    (void)e.name.assign(id.name);
    (void)e.id.assign(id.merge_id);
    (void)e.sysfs.assign(d.sysfs());
    (void)e.unique.assign(svc::input::forced_unique_name(id, unique).view());
    (void)e.stem.assign(id.id);
    e.unique_hash = id.unique_hash;
    e.unique_filenames = id.unique_filenames;
    e.mod = d.mod();
    e.key_bits = d.key_bits();
    e.abs_bits = d.abs_bits();
}

}

RosterPublisher::RosterPublisher(
    svc::input::InputService& svc,
    infra::OptRef<DeviceRosterCell> cell
) noexcept
    : svc_(svc),
      cell_(cell) {}

void RosterPublisher::set_unique_rows(const svc::input::KeyList& rows) noexcept {
    unique_rows_ = rows;
    owed_ = true;
}

void RosterPublisher::refresh() noexcept {
    if (!cell_)
        return;
    const svc::input::InputServiceCounts& census = svc_.counters().record();
    for (const svc::PlayerIndex p : svc::kPlayers) {
        const svc::input::SlotHashes now = census.hashes[p];
        if (now == slots_[p])
            continue;
        slots_[p] = now;
        owed_ = true;
    }
    if (!owed_ && image_.kbd_emu == svc_.kbd_emu())
        return;
    owed_ = false;
    publish_();
}

void RosterPublisher::publish_() noexcept {
    for (std::optional<RosterEntry>& e : image_.entries)
        e.reset();
    image_.kbd_emu = svc_.kbd_emu();
    std::size_t listed = 0;
    std::size_t self = 0;
    for (const svc::input::InputDevice& d : svc_.devices()) {
        const std::optional<svc::DeviceSlot> slot = svc::DeviceSlot::at(self++);
        if (!slot)
            break;
        if (!d.facts().owns_identity(*slot))
            continue;
        fill_entry(image_.entries[listed].emplace(), d, *slot, svc_.player_of(d), unique_rows_);
        ++listed;
    }
    cell_->publish(image_);
}

}
