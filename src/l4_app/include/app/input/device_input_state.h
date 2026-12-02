// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "app/input/raw_key_edge.h"
#include "infra/indexed_array.h"
#include "svc/input/device_table.h"
#include "svc/types.h"

namespace mister::app::input {

struct DeviceInputState {
    svc::JoyMask prev_menu{};
    std::uint32_t key = 0;
    KeyDownSet ui_down{};
    friend constexpr bool operator==(const DeviceInputState&, const DeviceInputState&) = default;
};

using DeviceInputStates = infra::
    IndexedArray<DeviceInputState, svc::input::DeviceTable::kMaxDevices, svc::DeviceSlot>;

}
