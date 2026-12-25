// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

#include "infra/fixed_str.h"
#include "infra/prelude.h"
#include "os/connect/bt_addr.h"
#include "svc/input/device_identity.h"
#include "svc/input/device_index_maps.h"
#include "svc/types.h"

namespace mister::app::input {

enum class DeviceKind : std::uint8_t {
    Gamepad,
    FightStick,
    Wheel,
    LightGun,
    Keyboard,
    Mouse,
    Spinner,
    Other,
};

enum class DeviceBus : std::uint8_t { Usb, Bluetooth, Other };

inline constexpr std::size_t kRosterTextCap = 128;

inline constexpr std::size_t kRosterPathCap = 512;

struct RosterEntry {

    svc::KeyHash key{};

    svc::DeviceSlot slot{};
    DeviceKind kind = DeviceKind::Other;
    DeviceBus bus = DeviceBus::Other;
    svc::MapOrigin map = svc::MapOrigin::Default;
    bool rumble = false;
    svc::Vid vid{};
    svc::Pid pid{};
    std::optional<svc::PlayerIndex> player{};

    std::optional<os::connect::BtAddr> addr{};
    FixedStr<kRosterTextCap, StrFit::Clip> name{};

    FixedStr<kRosterTextCap, StrFit::Clip> id{};
    FixedStr<kRosterPathCap, StrFit::Clip> sysfs{};
    FixedStr<kRosterTextCap, StrFit::Clip> unique{};

    FixedStr<kRosterTextCap, StrFit::Clip> stem{};
    std::uint32_t unique_hash = 0;
    bool unique_filenames = false;
    bool mod = false;

    svc::input::DeviceIndexMaps::KeyBits key_bits{};
    svc::input::DeviceIndexMaps::AbsBits abs_bits{};

    [[nodiscard]] svc::input::DeviceIdentity identity() const {
        svc::input::DeviceIdentity out{};
        out.vid = vid;
        out.pid = pid;
        out.id = std::string(stem.view());
        out.merge_id = std::string(id.view());
        out.unique_hash = unique_hash;
        out.unique_filenames = unique_filenames;
        return out;
    }
};

}
