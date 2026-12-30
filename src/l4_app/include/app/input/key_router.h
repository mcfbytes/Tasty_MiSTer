// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <utility>

#include "app/input/device_input_state.h"
#include "app/input/input_decode_tally.h"
#include "app/input/key_focus.h"
#include "app/input/launcher_key_bridge.h"
#include "app/input/raw_key_edge.h"
#include "cores/host_policy.h"
#include "cores/input_sink.h"
#include "cores/key_policy.h"
#include "hal/types.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "os/clock.h"
#include "proto/ps2_keyboard.h"
#include "svc/input/device_report.h"
#include "svc/types.h"

namespace mister::app::input {

namespace detail {

enum class HotkeyGate : std::uint8_t { Always, GuiHeld, AltOrGuiUnlessCoreKeyboard };
}

class KeyRouter {
    TASTY_SEAT_RESIDENT(Input);

public:
    struct Ends {
        bool grabbed;
        KeyFocus focus;
        proto::Ps2Keyboard& kbd;
        InputDecodeTally& tally;
        infra::OptRef<LauncherKeyBridge> bridge{};
        infra::OptRef<cores::IInputSink> sink{};
    };

    explicit KeyRouter(const os::IClock& clock) noexcept : clock_(clock) {}

    KeyRouter(const KeyRouter&) = delete;
    KeyRouter& operator=(const KeyRouter&) = delete;

    void bind(const cores::HostPolicy& policy) noexcept;

    void note_f12_word(hal::LinkWord word) noexcept { f12_mod_needed_ = word != hal::LinkWord{}; }

    [[nodiscard]] bool f12_mod_needed() const noexcept { return f12_mod_needed_; }

    static void note_withheld(const svc::input::DeviceReport& r, DeviceInputState& state) noexcept;

    template <class MenuSink>
    void route(
        const svc::input::DeviceReport& r,
        svc::DeviceSlot slot,
        const Ends& ends,
        DeviceInputStates& devices,
        MenuSink& menu
    );

private:
    [[nodiscard]] bool is_osd_toggle_(
        svc::EvdevCode code,
        const DeviceInputStates& devices
    ) const noexcept;

    [[nodiscard]] KeyIntent menu_intent_(const DeviceInputStates& devices) const noexcept;
    [[nodiscard]] static bool gate_open_(
        detail::HotkeyGate gate,
        bool core_owns_keyboard,
        const DeviceInputStates& devices
    ) noexcept;

    [[nodiscard]] std::optional<svc::EvdevCode> hotkey_of_(
        svc::input::KeyEvent edge,
        bool core_owns_keyboard,
        const DeviceInputStates& devices
    ) noexcept;

    const os::IClock& clock_;

    cores::KeyPolicy key_policy_{};
    bool gui_latched_ = false;

    bool f12_mod_needed_ = false;
    bool forces_gui_f12_ = false;

    KeyDownSet hotkeys_down_{};
    KeyDownSet shifted_down_{};
};

}
