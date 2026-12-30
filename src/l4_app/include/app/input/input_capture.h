// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <span>

#include "app/input/capture_arm.h"
#include "app/input/capture_frame.h"
#include "app/input/capture_hit.h"
#include "app/input/chord_capture.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "svc/types.h"

namespace mister::svc::input {
class InputDevice;
class InputService;
}

namespace mister::app::input {

class InputCapture {
    TASTY_SEAT_RESIDENT(Input);

public:
    InputCapture(
        const CaptureArmCell& arm,
        CaptureHitCell& hit,
        infra::OptRef<CaptureFrameCell> frame
    ) noexcept
        : arm_cell_(arm),
          hit_cell_(hit),
          frame_cell_(frame) {}

    [[nodiscard]] bool begin_batch(svc::input::InputService& svc) noexcept;

    [[nodiscard]] bool one_hit() const noexcept {
        return arm_.armed && (arm_.mode == CaptureMode::OneHit || latches_());
    }

    [[nodiscard]] bool streams(const svc::input::InputDevice& d) const noexcept;
    void note_frame(const svc::input::InputDevice& d) noexcept;

    [[nodiscard]] ChordCapture& chord() noexcept { return chord_; }

    void publish_frame(std::span<const svc::input::InputDevice> devices) noexcept;

    [[nodiscard]] bool answer(const svc::input::InputDevice& d, svc::DeviceSlot slot);

private:
    [[nodiscard]] bool latches_() const noexcept {
        return arm_.mode == CaptureMode::Define || arm_.mode == CaptureMode::DefineCore;
    }

    [[nodiscard]] CaptureHit hit_of_(
        const svc::input::InputDevice& d,
        svc::DeviceSlot slot,
        svc::EvdevCode code
    ) const;

    [[nodiscard]] bool answer_latched_(const svc::input::InputDevice& d, svc::DeviceSlot slot);

    [[nodiscard]] bool answer_menu_(const svc::input::InputDevice& d, svc::DeviceSlot slot);

    void publish_menu_(const svc::input::InputDevice& d, svc::DeviceSlot slot, CaptureKind kind);

    void publish_chord_() noexcept;

    const CaptureArmCell& arm_cell_;
    CaptureHitCell& hit_cell_;
    infra::OptRef<CaptureFrameCell> frame_cell_;
    CaptureArmCell::Reader arm_reader_{};
    CaptureArm arm_{};
    CaptureToken served_{};
    std::optional<CaptureHit> latched_{};
    std::optional<svc::DeviceSlot> menu_held_{};
    CaptureFrame frame_{};
    bool streaming_ = false;
    ChordCapture chord_{};
};

}
