// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <type_traits>

#include "infra/error.h"
#include "infra/percent.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "os/connect/bt_addr.h"
#include "os/connect/bt_device_path.h"
#include "os/connect/bt_kind.h"
#include "os/connect/bluez_rows.h"
#include "os/connect/bt_name.h"
#include "os/connect/dbus_incoming.h"
#include "os/connect/dbus_object_path.h"
#include "os/connect/rssi_dbm.h"

namespace mister::os::connect {

struct BluezObjectsAdapter {
    TASTY_SEAT_EXEMPT(component);

    DbusObjectPath path{};
    std::optional<BtAddr> address;
    std::optional<BtName> alias;
    std::optional<bool> powered;
    std::optional<bool> pairable;
    std::optional<bool> discovering;
    std::uint8_t props_truncated = 0;
};

struct BluezObjectsDevice {
    TASTY_SEAT_EXEMPT(component);

    BtDevicePath path{};
    std::optional<BtAddr> address;
    std::optional<BtName> alias;
    std::optional<BtKind> kind;
    std::optional<bool> paired;
    std::optional<bool> trusted;
    std::optional<bool> connected;
    std::optional<RssiDbm> rssi;
    std::optional<bool> hid;

    std::optional<infra::Percent> battery;
    std::uint8_t props_truncated = 0;
};

struct BluezObjectsBattery {
    TASTY_SEAT_EXEMPT(component);

    BtDevicePath path{};
    std::optional<infra::Percent> percentage;
};

struct BluezObjectsRemoved {
    TASTY_SEAT_EXEMPT(component);

    DbusObjectPath path{};
    bool device = false;
    bool battery = false;
};

class BluezObjects {
    TASTY_SEAT_EXEMPT(component);

public:
    static constexpr std::size_t kMaxAdapters = 2;
    static constexpr std::size_t kMaxDevices = 32;
    static constexpr std::string_view kObjectManagerInterface{"org.freedesktop.DBus.ObjectManager"};
    static constexpr std::string_view kPropertiesInterface{"org.freedesktop.DBus.Properties"};
    static constexpr std::string_view kAdapterInterface{"org.bluez.Adapter1"};
    static constexpr std::string_view kDeviceInterface{"org.bluez.Device1"};
    static constexpr std::string_view kBatteryInterface{"org.bluez.Battery1"};
    static constexpr std::string_view kManagedObjectsSignature{"a{oa{sa{sv}}}"};
    static constexpr std::string_view kInterfacesAddedSignature{"oa{sa{sv}}"};
    static constexpr std::string_view kInterfacesRemovedSignature{"oas"};
    static constexpr std::string_view kPropertiesChangedSignature{"sa{sv}as"};
    static constexpr std::string_view kHidUuid{"00001124-0000-1000-8000-00805f9b34fb"};
    static constexpr std::string_view kHidOverGattUuid{"00001812-0000-1000-8000-00805f9b34fb"};

    [[nodiscard]] static Ex<BluezObjects> from_managed_objects(
        const DbusIncoming& message
    ) noexcept;

    [[nodiscard]] static Ex<BluezObjects> from_interfaces_added(
        const DbusIncoming& message
    ) noexcept;

    [[nodiscard]] static Ex<BluezObjects> from_properties_changed(
        const DbusIncoming& message
    ) noexcept;

    [[nodiscard]] static Ex<BluezObjectsRemoved> from_interfaces_removed(
        const DbusIncoming& message
    ) noexcept;

    [[nodiscard]] std::span<const BluezObjectsAdapter> adapters() const noexcept {
        return adapters_.taken();
    }

    [[nodiscard]] std::span<const BluezObjectsDevice> devices() const noexcept {
        return devices_.taken();
    }

    [[nodiscard]] std::span<const BluezObjectsBattery> batteries() const noexcept {
        return batteries_.taken();
    }

    void note_interface_skipped() noexcept { ++interfaces_skipped_; }

    [[nodiscard]] std::size_t interfaces_skipped() const noexcept { return interfaces_skipped_; }

    [[nodiscard]] infra::Tally rows_dropped() const noexcept { return rows_dropped_; }

private:
    BluezRows<BluezObjectsAdapter, kMaxAdapters> adapters_{};
    BluezRows<BluezObjectsDevice, kMaxDevices> devices_{};
    BluezRows<BluezObjectsBattery, kMaxDevices> batteries_{};
    std::size_t interfaces_skipped_ = 0;
    infra::Tally rows_dropped_{};
};

static_assert(std::is_trivially_copyable_v<BluezObjectsAdapter>);
static_assert(std::is_trivially_copyable_v<BluezObjectsDevice>);
static_assert(std::is_trivially_copyable_v<BluezObjectsBattery>);
static_assert(std::is_trivially_copyable_v<BluezObjects>);

}
