// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "infra/prelude.h"
#include "infra/seat.h"
#include "svc/input/device_facts.h"
#include "svc/input/joycon_half.h"
#include "svc/input/led_path.h"
#include "svc/types.h"

namespace mister::svc::input {

struct JoyConReading {
    DeviceSlot slot{};
    JoyConSide side{};
    LedLevel number{};
};

struct JoyConPair {
    DeviceSlot left{};
    DeviceSlot right{};
    LedLevel number{};
    friend constexpr bool operator==(const JoyConPair&, const JoyConPair&) = default;
};

[[nodiscard]] std::vector<JoyConPair> pair_joycons(std::span<const JoyConReading> halves);

struct JoyConAsk {
    KeyHash left{};
    KeyHash right{};
    JoyConHold hold = JoyConHold::Alone;
    friend constexpr bool operator==(const JoyConAsk&, const JoyConAsk&) = default;
};

class JoyConPairs {
    TASTY_SEAT_RESIDENT(Diag);

public:
    explicit JoyConPairs(std::string_view sys_root = "/sys") noexcept : sys_root_(sys_root) {}

    void join(std::span<DeviceFacts* const> nodes);

    void answer(const JoyConAsk& ask) const noexcept;

private:
    struct Half {
        KeyHash key{};
        JoyConSide side{};
        std::string sysfs{};
    };

    [[nodiscard]] std::optional<LedPath> leds_of_(KeyHash key, JoyConSide side) const noexcept;

    [[nodiscard]] std::optional<LedLevel> free_number_() const noexcept;

    std::string_view sys_root_;
    std::vector<Half> halves_{};
};

}
