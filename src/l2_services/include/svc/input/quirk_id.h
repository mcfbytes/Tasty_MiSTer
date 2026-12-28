// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "svc/types.h"

namespace mister::svc::input {

enum class QuirkId : std::uint16_t {
    None = 0,
    Mssp,
    AtariVcs,
    DialOverlay,
    DialPad,
    LightGun,
    OpenFire,
    Wheel,

    Ds3,
    Ds4,
    Ds4Touch,

    Wiimote,
    TouchGun,
    LightGunCrt,
    LightGunMouse,
    Jamma,
    Jamma2,
    Shift,
    MadCatz360,
    JoyConLeft,
    JoyConRight,
    Count,
};

inline constexpr QuirkId kQuirkCount = QuirkId::Count;

inline constexpr Deadzone kDeadzoneNone{0};
inline constexpr Deadzone kDeadzoneDualShock{10};
inline constexpr Deadzone kDeadzoneDefault{2};

struct QuirkTraits {
    QuirkId id = QuirkId::None;
    Deadzone deadzone = kDeadzoneDefault;
    bool dualshock_axes = false;
    bool touchpad = false;
    bool pdsp = false;
    bool stick_arm = true;
    bool menu_axis_keys = true;
    bool wheel = false;
};

inline constexpr std::array<QuirkTraits, static_cast<std::size_t>(kQuirkCount)> kQuirkTraits{{

    {QuirkId::None},
    {QuirkId::Mssp, kDeadzoneDefault, false, false, true},
    {QuirkId::AtariVcs},
    {QuirkId::DialOverlay, kDeadzoneDefault, false, false, true},
    {QuirkId::DialPad},
    {QuirkId::LightGun, kDeadzoneNone, false, false, false, false},
    {QuirkId::OpenFire, kDeadzoneNone, false, false, false, false},
    {QuirkId::Wheel, kDeadzoneNone, false, false, false, false, false, true},
    {QuirkId::Ds3, kDeadzoneDualShock, true},
    {QuirkId::Ds4, kDeadzoneDualShock, true},
    {QuirkId::Ds4Touch, kDeadzoneDefault, true, true},
    {QuirkId::Wiimote},
    {QuirkId::TouchGun, kDeadzoneNone, false, false, false, false},
    {QuirkId::LightGunCrt, kDeadzoneNone, false, false, false, false},
    {QuirkId::LightGunMouse, kDeadzoneNone, false, false, false, false},
    {QuirkId::Jamma},
    {QuirkId::Jamma2},
    {QuirkId::Shift},
    {QuirkId::MadCatz360},
    {QuirkId::JoyConLeft},
    {QuirkId::JoyConRight},

}};

constexpr bool quirk_rows_are_indexed() noexcept {
    for (std::size_t i = 0; i < static_cast<std::size_t>(kQuirkCount); ++i)
        if (kQuirkTraits[i].id != static_cast<QuirkId>(i))
            return false;
    return true;
}

static_assert(quirk_rows_are_indexed(), "every QuirkId needs its row in kQuirkTraits");

[[nodiscard]] constexpr const QuirkTraits& quirk_traits(QuirkId q) noexcept {
    return kQuirkTraits[static_cast<std::size_t>(q)];
}

}
