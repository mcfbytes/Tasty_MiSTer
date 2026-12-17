// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/input/capture_arm.h"
#include "app/input/capture_frame.h"
#include "app/input/capture_hit.h"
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
        svc::input::InputService& svc,
        const CaptureArmCell& arm,
        CaptureHitCell& hit,
        infra::OptRef<CaptureFrameCell> frame
    ) noexcept;

    [[nodiscard]] bool begin_batch() noexcept;

    [[nodiscard]] bool one_hit() const noexcept {
        return arm_.armed && arm_.mode == CaptureMode::OneHit;
    }

    [[nodiscard]] bool streams(const svc::input::InputDevice& d) const noexcept;
    void note_frame(const svc::input::InputDevice& d) noexcept;

    void publish_frame() noexcept;

    [[nodiscard]] bool answer(const svc::input::InputDevice& d, svc::DeviceSlot slot);

private:
    svc::input::InputService& svc_;
    const CaptureArmCell& arm_cell_;
    CaptureHitCell& hit_cell_;
    infra::OptRef<CaptureFrameCell> frame_cell_;
    CaptureArmCell::Reader arm_reader_{};
    CaptureArm arm_{};
    CaptureToken served_{};
    CaptureFrame frame_{};
    bool streaming_ = false;
};

}
