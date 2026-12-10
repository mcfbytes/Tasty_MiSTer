// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/seat.h"
#include "svc/input/advanced_map.h"
#include "svc/input/device_roles.h"
#include "svc/input/gun.h"
#include "svc/input/key_layer.h"

namespace mister::svc::input {

struct DeviceEngines {
    TASTY_SEAT_EXEMPT(component);
    KeyLayer keys{};
    AdvancedState advanced{};
    GunState gun{};
    DeviceRole role{};
};

}
