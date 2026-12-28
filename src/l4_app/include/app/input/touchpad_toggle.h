// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "infra/prelude.h"
#include "infra/seat.h"
#include "svc/input/input_notice.h"
#include "svc/types.h"

namespace mister::svc::input {
class InputDevice;
class InputService;
}

namespace mister::app::input {

class TouchpadToggle {
    TASTY_SEAT_RESIDENT(Input);

public:
    [[nodiscard]] bool on_report(
        const svc::input::InputDevice& d,
        bool osd_visible,
        svc::input::InputService& svc
    ) noexcept;

    [[nodiscard]] std::optional<svc::input::InputNotice> take_notice() noexcept;

private:
    std::optional<svc::KeyHash> taken_{};
    std::optional<svc::input::InputNotice> notice_{};
};

}
