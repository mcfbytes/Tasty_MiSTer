// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <memory>
#include <optional>

#include "app/input/capture_arm.h"
#include "app/input/capture_frame.h"
#include "app/input/capture_hit.h"
#include "app/input/device_roster.h"
#include "app/input/input_notice.h"
#include "app/input/joymap_ends.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/wake_flag.h"

namespace mister::ui {

class ControllerPort {
    TASTY_SEAT_RESIDENT(Ui);

public:
    struct Wiring {
        infra::OptRef<const app::input::DeviceRosterCell> roster{};
        infra::OptRef<const app::input::JoyMapEnds> ends{};

        infra::OptRef<xthread::WakeFlag> players_reset{};

        infra::OptRef<const app::input::InputNoticeCell> notice{};
    };

    explicit ControllerPort(Wiring wiring);

    bool pump() noexcept;

    [[nodiscard]] const app::input::DeviceRoster* roster() const noexcept {
        return copied_ ? copy_.get() : nullptr;
    }

    [[nodiscard]] std::optional<app::CaptureToken> stream(svc::KeyHash device) noexcept;

    [[nodiscard]] std::optional<app::CaptureToken> stream_guns() noexcept;

    [[nodiscard]] bool has_light_gun() const noexcept;

    [[nodiscard]] std::optional<app::CaptureToken> arm_one(app::input::CaptureMode mode) noexcept;

    [[nodiscard]] std::optional<app::CaptureToken> record_chord() noexcept;

    [[nodiscard]] std::optional<app::input::CaptureHit> hit() noexcept;

    [[nodiscard]] std::optional<svc::input::InputNotice> take_notice() noexcept;

    void disarm() noexcept;

    [[nodiscard]] const std::optional<app::input::CaptureFrame>& frame() const noexcept {
        return frame_;
    }

    void reset_players() noexcept;

private:
    [[nodiscard]] std::optional<app::CaptureToken> arm_(
        app::input::CaptureMode mode,
        svc::KeyHash device
    ) noexcept;

    Wiring wiring_;
    app::input::DeviceRosterCell::Reader roster_reader_{};
    app::input::CaptureFrameCell::Reader frame_reader_{};
    app::input::CaptureHitCell::Reader hit_reader_{};
    app::input::InputNoticeCell::Reader notice_reader_{};
    std::unique_ptr<app::input::DeviceRoster> copy_;
    std::unique_ptr<app::input::DeviceRoster> scratch_;
    bool copied_ = false;
    std::optional<app::input::CaptureFrame> frame_{};
    app::CaptureToken armed_{};
    app::input::CaptureMode armed_mode_ = app::input::CaptureMode::Stream;
};

}
