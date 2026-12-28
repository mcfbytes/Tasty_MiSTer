// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "infra/seat.h"
#include "svc/input/advanced_map.h"
#include "svc/input/device_roles.h"
#include "svc/input/gun.h"
#include "svc/input/input_notice.h"
#include "svc/input/joycon_half.h"
#include "svc/input/key_layer.h"
#include "svc/input/madcatz_stick.h"
#include "svc/input/spinner_mouse.h"
#include "svc/input/vcs_stick.h"

namespace mister::svc::input {

struct DeviceEngines {
    TASTY_SEAT_EXEMPT(component);
    KeyLayer keys{};
    AdvancedState advanced{};
    GunState gun{};
    DeviceRole role{};

    SpinnerMouse spinner{};
    VcsStick vcs{};
    MadCatzStick madcatz{};
    std::optional<JoyConHalf> joycon{};

    [[nodiscard]] std::optional<InputNotice> take_notice() noexcept {
        if (std::optional<InputNotice> n = gun.take_notice())
            return n;
        if (std::optional<InputNotice> n = vcs.take_notice())
            return n;
        return madcatz.take_notice();
    }
};

}
