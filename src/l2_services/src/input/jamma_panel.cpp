// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/input/jamma_panel.h"

#include <linux/input.h>

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <optional>

namespace mister::svc::input {

namespace {

enum class JammaButton : std::uint8_t {
    Coin,
    Start,
    Up,
    Down,
    Left,
    Right,
    B1,
    B2,
    B3,
    B4,
    B5,
    B6,
    B7,
    B8,
    Test,
    Tab,
    Enter,
    Pause,
    Service,
    Test2,
    Tilt,
};

[[nodiscard]] constexpr EvdevCode code_of(JammaButton b) noexcept {
    return EvdevCode{static_cast<std::uint16_t>(BTN_JOYSTICK + static_cast<std::uint16_t>(b))};
}

static_assert(code_of(JammaButton::Tilt) == EvdevCode{BTN_WEST}, "the table ends at 0x134");

enum class JammaSide : std::uint8_t { First, Second };

struct JammaKey {
    EvdevCode key;
    JammaSide side;
    JammaButton button;
    bool first_board_only;
};

constexpr JammaSide k1P = JammaSide::First;
constexpr JammaSide k2P = JammaSide::Second;
using JB = JammaButton;

constexpr JammaKey kJammaKeys[] = {

    {EvdevCode{KEY_5}, k1P, JB::Coin, false},      {EvdevCode{KEY_1}, k1P, JB::Start, false},
    {EvdevCode{KEY_UP}, k1P, JB::Up, false},       {EvdevCode{KEY_DOWN}, k1P, JB::Down, false},
    {EvdevCode{KEY_LEFT}, k1P, JB::Left, false},   {EvdevCode{KEY_RIGHT}, k1P, JB::Right, false},
    {EvdevCode{KEY_LEFTCTRL}, k1P, JB::B1, false}, {EvdevCode{KEY_LEFTALT}, k1P, JB::B2, false},
    {EvdevCode{KEY_SPACE}, k1P, JB::B3, false},    {EvdevCode{KEY_LEFTSHIFT}, k1P, JB::B4, false},
    {EvdevCode{KEY_Z}, k1P, JB::B5, false},        {EvdevCode{KEY_X}, k1P, JB::B6, false},
    {EvdevCode{KEY_C}, k1P, JB::B7, false},        {EvdevCode{KEY_V}, k1P, JB::B8, false},
    {EvdevCode{KEY_9}, k1P, JB::Test, true},       {EvdevCode{KEY_TAB}, k1P, JB::Tab, true},
    {EvdevCode{KEY_ENTER}, k1P, JB::Enter, true},  {EvdevCode{KEY_P}, k1P, JB::Pause, true},
    {EvdevCode{KEY_F1}, k1P, JB::Service, true},   {EvdevCode{KEY_F2}, k1P, JB::Test2, true},
    {EvdevCode{KEY_F3}, k1P, JB::Tilt, true},      {EvdevCode{KEY_6}, k2P, JB::Coin, false},
    {EvdevCode{KEY_2}, k2P, JB::Start, false},     {EvdevCode{KEY_R}, k2P, JB::Up, false},
    {EvdevCode{KEY_F}, k2P, JB::Down, false},      {EvdevCode{KEY_D}, k2P, JB::Left, false},
    {EvdevCode{KEY_G}, k2P, JB::Right, false},     {EvdevCode{KEY_A}, k2P, JB::B1, false},
    {EvdevCode{KEY_S}, k2P, JB::B2, false},        {EvdevCode{KEY_Q}, k2P, JB::B3, false},
    {EvdevCode{KEY_W}, k2P, JB::B4, false},        {EvdevCode{KEY_I}, k2P, JB::B5, false},
    {EvdevCode{KEY_K}, k2P, JB::B6, false},        {EvdevCode{KEY_J}, k2P, JB::B7, false},
    {EvdevCode{KEY_L}, k2P, JB::B8, false},

};

}

std::optional<JammaPanel> JammaPanel::of(DeviceRole role) noexcept {
    if (role.kind == RoleKind::Jamma)
        return JammaPanel{Sides{.first = kPlayers[0], .second = kPlayers[1]}, true};
    if (role.kind == RoleKind::Jamma2)
        return JammaPanel{Sides{.first = kPlayers[2], .second = kPlayers[3]}, false};
    return std::nullopt;
}

EvdevCode JammaPanel::read(EvdevCode key) const noexcept {
    const auto row = std::ranges::find(kJammaKeys, key, &JammaKey::key);
    if (row == std::end(kJammaKeys) || (row->first_board_only && !extras_))
        return key;
    return code_of(row->button);
}

HeldKeys JammaPanel::read(const HeldKeys& held) const noexcept {
    HeldKeys out = held;
    for (const JammaKey& k : kJammaKeys)
        if (held.contains(k.key) && read(k.key) != k.key)
            out = out.without(k.key).with(code_of(k.button));
    return out;
}

HeldKeys JammaPanel::keys_of(EvdevCode button) const noexcept {
    HeldKeys out{};
    for (const JammaKey& k : kJammaKeys)
        if (read(k.key) == button)
            out = out.with(k.key);
    return out == HeldKeys{} ? HeldKeys{}.with_or_unchanged(button) : out;
}

std::array<JammaPanel::Share, 2> JammaPanel::shares(const HeldKeys& held) const noexcept {
    std::array<Share, 2> out{Share{.player = sides_.first}, Share{.player = sides_.second}};
    auto& [first, second] = out;
    for (const JammaKey& k : kJammaKeys) {
        const EvdevCode button = read(k.key);
        if (button == k.key || !held.contains(k.key))
            continue;
        Share& side = k.side == JammaSide::First ? first : second;
        side.buttons = side.buttons.with(button);
    }
    return out;
}

}
