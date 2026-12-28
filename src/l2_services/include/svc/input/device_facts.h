// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include "infra/seat.h"
#include "svc/input/device_identity.h"
#include "svc/input/engine_types.h"
#include "svc/input/quirk_id.h"
#include "svc/types.h"

namespace mister::svc::input {

struct DeviceFacts {
    TASTY_SEAT_EXEMPT(component);
    std::string devname;
    bool mouse = false;
    bool accelerometer = false;
    std::string uniq;

    std::string mac;
    std::string sysfs;
    DeviceIdentity id{};
    QuirkId quirk = QuirkId::None;
    SpinnerPrediv spinner_prediv{};
    unsigned bind = 0;

    std::optional<DeviceSlot> joycon_mate{};

    [[nodiscard]] constexpr bool owns_identity(DeviceSlot self) const noexcept {
        return DeviceSlot::at(bind) == self;
    }

    [[nodiscard]] bool same_node_as(const DeviceFacts& other) const noexcept;

    void inherit_identity_from(const DeviceFacts& src);
};

}
