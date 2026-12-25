// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/input/capture_arm.h"
#include "app/input/captured_chord.h"
#include "infra/seat.h"
#include "svc/input/device_report.h"
#include "svc/input/held_keys.h"
#include "svc/input/key_event.h"
#include "svc/types.h"

namespace mister::svc::input {
class InputDevice;
class InputService;
}

namespace mister::app::input {

class ChordCapture {
    TASTY_SEAT_RESIDENT(Input);

public:
    void begin_batch(const CaptureArm& arm, const svc::input::InputService& svc) noexcept;

    [[nodiscard]] bool takes(const svc::input::InputDevice& d) const noexcept;

    [[nodiscard]] svc::input::DeviceReport take(
        const svc::input::InputDevice& d,
        svc::JoyMask prev_menu
    ) noexcept;

    [[nodiscard]] bool armed() const noexcept { return armed_; }

    [[nodiscard]] const CapturedChord& chord() const noexcept { return chord_; }

    [[nodiscard]] svc::KeyHash device() const noexcept { return device_; }

    [[nodiscard]] svc::KeyHash touched() const noexcept { return touched_; }

private:
    [[nodiscard]] bool hides_rule_edge_(const svc::input::KeyEvent& e) noexcept;
    void record_(const svc::input::InputDevice& d, svc::EvdevCode code) noexcept;

    bool armed_ = false;
    CaptureToken token_{};
    CapturedChord chord_{};
    svc::KeyHash device_{};
    svc::KeyHash touched_{};
    svc::input::HeldKeys down_{};
    svc::input::HeldKeys kept_{};
    svc::input::HeldKeys unseen_{};
};

}
