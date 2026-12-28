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

struct ModeKeyGate {
    bool takes_modes = false;
    bool core_owns_keyboard = false;
    bool gui_held = false;
    bool alt_held = false;
    bool num_lock_own = false;
    [[nodiscard]] bool admits(KbdEmuModeKey key) const noexcept;
};

class KbdEmuCycle {
    TASTY_SEAT_RESIDENT(Input);

public:
    void set_rules(svc::input::DeviceRoleRules rules) noexcept;

    void on_core(bool keyboard_first) noexcept;

    [[nodiscard]] bool on_report(
        const svc::input::InputDevice& d,
        const ModeKeyGate& gate
    ) noexcept;

    [[nodiscard]] svc::input::KbdEmu mode() const noexcept { return mode_; }

    [[nodiscard]] bool takes_keys(
        const svc::input::InputDevice& d,
        bool osd_visible
    ) const noexcept;
    [[nodiscard]] std::optional<svc::input::InputNotice> take_notice() noexcept;

private:
    [[nodiscard]] svc::input::KbdEmu next_() const noexcept;

    bool skip_mouse_ = false;
    bool pads_only_ = false;
    svc::input::KbdEmu mode_ = svc::input::KbdEmu::Off;
    bool notice_owed_ = false;
    bool took_mode_key_ = false;

    infra::EnumSet<KbdEmuModeKey> held_{};
    infra::EnumSet<KbdEmuModeKey> typed_{};
};

}
