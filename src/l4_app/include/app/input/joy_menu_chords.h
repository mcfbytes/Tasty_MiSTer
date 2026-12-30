// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/input/key_focus.h"
#include "app/input/raw_key_edge.h"
#include "infra/seat.h"
#include "svc/config/menu_confirm.h"
#include "svc/input/device_report.h"
#include "svc/types.h"

namespace mister::app::input {

class JoyMenuChords {
    TASTY_SEAT_RESIDENT(Input);

public:
    JoyMenuChords() = default;
    JoyMenuChords(const JoyMenuChords&) = delete;
    JoyMenuChords& operator=(const JoyMenuChords&) = delete;

    template <class MenuSink>
    void publish_joy_menu(
        const svc::input::DeviceReport& r,
        KeyFocus focus,
        bool suppressed,
        svc::JoyMask& prev_menu,
        MenuSink& sink
    );

    void set_confirm(svc::MenuConfirm confirm) noexcept { confirm_ = confirm; }

private:
    svc::MenuConfirm confirm_ = svc::MenuConfirm::East;

    svc::JoyMask osdbtn_{};
};

}
