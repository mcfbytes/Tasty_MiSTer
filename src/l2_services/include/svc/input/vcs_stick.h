// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>

#include "infra/prelude.h"
#include "infra/seat.h"
#include "proto/spinner_travel.h"
#include "svc/input/abs_value.h"
#include "svc/input/dial_level.h"
#include "svc/input/dial_report.h"
#include "svc/input/input_notice.h"
#include "svc/types.h"

namespace mister::svc::input {

class VcsStick {
    TASTY_SEAT_EXEMPT(component);

public:
    [[nodiscard]] static EvdevCode button_of(EvdevCode key) noexcept;

    void note_key(EvdevCode key, bool pressed) noexcept;

    [[nodiscard]] DialReport turn(AbsValue at) noexcept;

    [[nodiscard]] std::optional<InputNotice> take_notice() noexcept;

private:
    enum class Way : std::uint8_t { Down, Up };

    struct Held {
        bool top = false;
        bool bottom = false;
        bool atari = false;
        bool back = false;
        bool menu = false;

        [[nodiscard]] constexpr bool gesture() const noexcept {
            return top && bottom && back && !atari && !menu;
        }
    };

    Held held_{};
    std::optional<AbsValue> prev_{};
    std::optional<Way> latch_{};
    DialLevel level_{};
    proto::SpinnerTravel half_{};
    bool on_ = false;
    bool notice_owed_ = false;
};

}
