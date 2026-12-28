// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>

#include "infra/prelude.h"
#include "infra/seat.h"
#include "svc/input/abs_value.h"
#include "svc/input/dial_level.h"
#include "svc/input/dial_report.h"
#include "svc/input/input_notice.h"
#include "svc/types.h"

namespace mister::svc::input {

class MadCatzStick {
    TASTY_SEAT_EXEMPT(component);

public:
    void note_osd(bool up) noexcept { osd_up_ = up; }

    [[nodiscard]] bool takes_key(EvdevCode key, bool pressed) noexcept;

    [[nodiscard]] bool takes_hat() const noexcept { return mode_ != HatMode::Pad && !osd_up_; }

    [[nodiscard]] DialReport hat(AbsValue at) noexcept;

    [[nodiscard]] std::optional<InputNotice> take_notice() noexcept;

private:
    enum class HatMode : std::uint8_t { Pad, Paddle, Spinner };

    HatMode mode_ = HatMode::Pad;
    DialLevel level_{};
    bool thumb_ = false;
    bool guide_taken_ = false;
    bool osd_up_ = false;
    bool notice_owed_ = false;
};

}
