// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>

#include "infra/enum_set.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "svc/input/device_roles.h"
#include "svc/input/engine_types.h"

namespace mister::svc::input {
class InputDevice;
}

namespace mister::app::input {

enum class KbdEmuModeKey : std::uint8_t { NumLock, ScrollLock, F17, F18, F19, F20, kCount };

class KbdEmuCycle {
    TASTY_SEAT_RESIDENT(Input);

public:
    void set_rules(svc::input::DeviceRoleRules rules) noexcept;

    [[nodiscard]] bool on_report(const svc::input::InputDevice& d) noexcept;

    [[nodiscard]] svc::input::KbdEmu mode() const noexcept { return mode_; }

    [[nodiscard]] bool takes_keys(
        const svc::input::InputDevice& d,
        bool osd_visible
    ) const noexcept;
    [[nodiscard]] std::optional<svc::input::InputNotice> take_notice() noexcept;

private:
    bool skip_mouse_ = false;
    svc::input::KbdEmu mode_ = svc::input::KbdEmu::Off;
    bool notice_owed_ = false;
    bool took_mode_key_ = false;
    infra::EnumSet<KbdEmuModeKey> held_{};
};

}
