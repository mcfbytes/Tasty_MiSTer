// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "app/input/key_focus.h"
#include "app/input/launcher_key_bridge.h"
#include "app/input/raw_key_edge.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "svc/input/device_report.h"
#include "svc/types.h"

namespace mister::svc::input {
enum class MenuConfirm : std::uint8_t;
}

namespace mister::app::input {

class JoyMenuChords {
    TASTY_SEAT_RESIDENT(Input);

public:
    explicit JoyMenuChords(infra::OptRef<LauncherKeyBridge> launcher_keys) noexcept
        : launcher_keys_(launcher_keys) {}

    JoyMenuChords(const JoyMenuChords&) = delete;
    JoyMenuChords& operator=(const JoyMenuChords&) = delete;

    template <class MenuSink>
    void publish_joy_menu(
        const svc::input::DeviceReport& r,
        svc::DeviceSlot slot,
        KeyFocus focus,
        bool suppressed,
        svc::JoyMask& prev_menu,
        MenuSink& sink
    );

    void set_confirm(svc::input::MenuConfirm confirm) noexcept { confirm_ = confirm; }

private:
    infra::OptRef<LauncherKeyBridge> launcher_keys_;

    svc::input::MenuConfirm confirm_{};

    svc::JoyMask osdbtn_{};
};

}
