// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "infra/indexed_array.h"
#include "infra/seat.h"
#include "os/connect/bluez_objects.h"
#include "os/connect/bt_addr.h"
#include "os/connect/bt_device_path.h"
#include "os/connect/bt_kind.h"
#include "os/connect/dbus_object_path.h"
#include "svc/connect/bt_presence.h"

namespace mister::svc::connect {

struct AdapterPlaces {
    std::uint8_t v = 0;
    using affine_count = AdapterPlaces;

    [[nodiscard]] constexpr std::size_t size() const noexcept {
        const std::size_t places = v;
        return places;
    }

    [[nodiscard]] constexpr bool has_room(AdapterPlaces places) const noexcept {
        return v < places.v;
    }

    [[nodiscard]] constexpr bool is_empty() const noexcept { return v == 0; }

    [[nodiscard]] constexpr AdapterPlaces next() const noexcept {
        const std::uint8_t place = static_cast<std::uint8_t>(v + 1);
        return AdapterPlaces{place};
    }

    friend constexpr bool operator==(AdapterPlaces, AdapterPlaces) = default;
};

inline constexpr AdapterPlaces kAdapterPlaces{os::connect::BluezObjects::kMaxAdapters};

struct DevicePlaces {
    std::uint8_t v = 0;
    using affine_count = DevicePlaces;

    [[nodiscard]] constexpr std::size_t size() const noexcept {
        const std::size_t places = v;
        return places;
    }

    [[nodiscard]] constexpr bool has_room(DevicePlaces places) const noexcept {
        return v < places.v;
    }

    [[nodiscard]] constexpr bool is_empty() const noexcept { return v == 0; }

    [[nodiscard]] constexpr bool covers(DevicePlaces place) const noexcept { return place.v < v; }

    [[nodiscard]] constexpr DevicePlaces next() const noexcept {
        const std::uint8_t place = static_cast<std::uint8_t>(v + 1);
        return DevicePlaces{place};
    }

    [[nodiscard]] constexpr DevicePlaces last() const noexcept {
        const std::uint8_t place = static_cast<std::uint8_t>(v - 1);
        return DevicePlaces{place};
    }

    friend constexpr bool operator==(DevicePlaces, DevicePlaces) = default;
};

inline constexpr DevicePlaces kDevicePlaces{os::connect::BluezObjects::kMaxDevices};

class BtInventory {
    TASTY_SEAT_EXEMPT(component);

public:
    using Adapter = os::connect::BluezObjectsAdapter;
    using Device = os::connect::BluezObjectsDevice;

    [[nodiscard]] std::span<const Device> devices() const noexcept {
        return devices_.prefix(device_count_);
    }

    [[nodiscard]] bool adapters_empty() const noexcept { return adapter_count_.is_empty(); }

    [[nodiscard]] const Adapter& primary_adapter() const noexcept {
        return adapters_[AdapterPlaces{}];
    }

    [[nodiscard]] Adapter* find_adapter(const os::connect::DbusObjectPath& path) noexcept {
        for (auto& adapter : adapters_.prefix(adapter_count_))
            if (adapter.path == path)
                return &adapter;
        return nullptr;
    }

    [[nodiscard]] Device* find_device(const os::connect::BtDevicePath& path) noexcept {
        for (auto& device : devices_.prefix(device_count_))
            if (device.path == path)
                return &device;
        return nullptr;
    }

    [[nodiscard]] const Device* find_device(os::connect::BtAddr addr) const noexcept {
        for (const auto& device : devices_.prefix(device_count_))
            if (device.path.addr() == addr)
                return &device;
        return nullptr;
    }

    [[nodiscard]] std::optional<os::connect::BtDevicePath> device_path(
        os::connect::BtAddr addr
    ) const noexcept {
        const auto* device = find_device(addr);
        if (!device)
            return std::nullopt;
        return device->path;
    }

    [[nodiscard]] os::connect::BtKind device_kind(os::connect::BtAddr addr) const noexcept {
        const auto* device = find_device(addr);
        if (!device)
            return os::connect::BtKind::Other;
        return device->kind.value_or(os::connect::BtKind::Other);
    }

    [[nodiscard]] bool trusted(os::connect::BtAddr addr) const noexcept {
        const auto* device = find_device(addr);
        return device && device->trusted && *device->trusted;
    }

    void set_paired(os::connect::BtAddr addr, bool value) noexcept {
        if (auto* device = mutable_device(addr))
            device->paired = value;
    }

    void set_trusted(os::connect::BtAddr addr, bool value) noexcept {
        if (auto* device = mutable_device(addr))
            device->trusted = value;
    }

    void set_connected(os::connect::BtAddr addr, bool value) noexcept {
        if (auto* device = mutable_device(addr))
            device->connected = value;
    }

    void drop_device(os::connect::BtAddr addr) noexcept {
        for (DevicePlaces at{}; device_count_.covers(at);) {
            if (!(devices_[at].path.addr() == addr)) {
                at = at.next();
                continue;
            }
            devices_[at] = devices_[device_count_.last()];
            device_count_ = device_count_.last();
        }
    }

    void drop_device(const os::connect::BtDevicePath& path) noexcept {
        for (DevicePlaces at{}; device_count_.covers(at); at = at.next()) {
            if (!(devices_[at].path == path))
                continue;
            devices_[at] = devices_[device_count_.last()];
            device_count_ = device_count_.last();
            return;
        }
    }

    void replace(const os::connect::BluezObjects& objects) noexcept {
        adapter_count_ = AdapterPlaces{};
        device_count_ = DevicePlaces{};
        for (const auto& adapter : objects.adapters()) {
            if (!adapter_count_.has_room(kAdapterPlaces))
                break;
            adapters_[adapter_count_] = adapter;
            adapter_count_ = adapter_count_.next();
        }
        for (const auto& device : objects.devices()) {
            if (!device_count_.has_room(kDevicePlaces))
                break;
            devices_[device_count_] = device;
            device_count_ = device_count_.next();
        }
    }

    void merge(const os::connect::BluezObjects& objects) noexcept {
        for (const auto& adapter : objects.adapters()) {
            if (auto* slot = find_adapter(adapter.path)) {
                merge_adapter(*slot, adapter);
            } else if (adapter_count_.has_room(kAdapterPlaces)) {
                adapters_[adapter_count_] = adapter;
                adapter_count_ = adapter_count_.next();
            }
        }
        for (const auto& device : objects.devices()) {
            if (auto* slot = find_device(device.path)) {
                merge_device(*slot, device);
            } else if (device_count_.has_room(kDevicePlaces)) {
                devices_[device_count_] = device;
                device_count_ = device_count_.next();
            }
        }
    }

    void clear() noexcept {
        adapter_count_ = AdapterPlaces{};
        device_count_ = DevicePlaces{};
    }

    void set_presence(BtPresence presence) noexcept { presence_ = presence; }

    [[nodiscard]] BtPresence presence() const noexcept { return presence_; }

    void update_presence(bool daemon_up) noexcept {
        if (!daemon_up) {
            presence_ = BtPresence::NoDaemon;
            return;
        }
        if (adapter_count_.is_empty()) {
            presence_ = BtPresence::NoAdapter;
            return;
        }
        const bool powered = primary_adapter().powered && *primary_adapter().powered;
        presence_ = powered ? BtPresence::Ready : BtPresence::Off;
    }

private:
    [[nodiscard]] Device* mutable_device(os::connect::BtAddr addr) noexcept {
        for (auto& device : devices_.prefix(device_count_))
            if (device.path.addr() == addr)
                return &device;
        return nullptr;
    }

    static void merge_adapter(Adapter& into, const Adapter& from) noexcept {
        if (from.address)
            into.address = from.address;
        if (from.alias)
            into.alias = from.alias;
        if (from.powered)
            into.powered = from.powered;
        if (from.pairable)
            into.pairable = from.pairable;
        if (from.discovering)
            into.discovering = from.discovering;
    }

    static void merge_device(Device& into, const Device& from) noexcept {
        if (from.address)
            into.address = from.address;
        if (from.alias)
            into.alias = from.alias;
        if (from.kind)
            into.kind = from.kind;
        if (from.paired)
            into.paired = from.paired;
        if (from.trusted)
            into.trusted = from.trusted;
        if (from.connected)
            into.connected = from.connected;
        if (from.rssi)
            into.rssi = from.rssi;
        if (from.hid)
            into.hid = from.hid;
    }

    infra::IndexedArray<Adapter, kAdapterPlaces.size(), AdapterPlaces> adapters_{};
    AdapterPlaces adapter_count_{};
    infra::IndexedArray<Device, kDevicePlaces.size(), DevicePlaces> devices_{};
    DevicePlaces device_count_{};
    BtPresence presence_ = BtPresence::NoBus;
};

}
