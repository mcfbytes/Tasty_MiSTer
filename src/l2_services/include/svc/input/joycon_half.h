// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "infra/enum_set.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "svc/input/abs_value.h"
#include "svc/input/quirk_id.h"
#include "svc/types.h"

namespace mister::svc::input {

enum class JoyConSide : std::uint8_t { Left, Right };

enum class JoyConHold : std::uint8_t { Alone, Joined };

[[nodiscard]] constexpr std::optional<JoyConSide> joycon_side(QuirkId quirk) noexcept {
    if (quirk == QuirkId::JoyConLeft)
        return JoyConSide::Left;
    if (quirk == QuirkId::JoyConRight)
        return JoyConSide::Right;
    return std::nullopt;
}

class JoyConHalf {
    TASTY_SEAT_EXEMPT(component);

public:
    struct HatMove {
        EvdevCode axis{};
        AbsValue value{};
        friend constexpr bool operator==(const HatMove&, const HatMove&) = default;
    };

    constexpr JoyConHalf(JoyConSide side, JoyConHold hold) noexcept : side_(side), hold_(hold) {}

    [[nodiscard]] constexpr JoyConSide side() const noexcept { return side_; }

    [[nodiscard]] constexpr bool joined() const noexcept { return hold_ == JoyConHold::Joined; }

    [[nodiscard]] AbsValue oriented(EvdevCode code, AbsValue value) const noexcept;

    [[nodiscard]] std::optional<HatMove> take_direction(EvdevCode code, bool pressed) noexcept;

    void note_key(EvdevCode code, bool pressed) noexcept;

    [[nodiscard]] bool asks() const noexcept { return asking_ == AskKeys::all(); }

    void resume_from(const JoyConHalf& before) noexcept;

private:
    enum class AskKey : std::uint8_t { Shoulder, Trigger, Stick, kCount };
    using AskKeys = infra::EnumSet<AskKey>;
    [[nodiscard]] static std::optional<AskKey> ask_key(EvdevCode code) noexcept;

    JoyConSide side_;
    JoyConHold hold_;
    AskKeys asking_{};

    std::array<bool, 4> directions_{};
};

}
