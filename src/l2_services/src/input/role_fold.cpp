// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/input/role_fold.h"

#include <linux/input.h>

#include <algorithm>
#include <cstdint>
#include <optional>

#include "input_rules.h"
#include "svc/input/device_roles.h"
#include "svc/input/input_device.h"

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

struct JammaBoard {
    PlayerIndex first;
    PlayerIndex second;
    bool extras;

    [[nodiscard]] constexpr bool reads(const JammaKey& k) const noexcept {
        return extras || !k.first_board_only;
    }

    [[nodiscard]] constexpr PlayerIndex player(JammaSide side) const noexcept {
        return side == JammaSide::First ? first : second;
    }
};

constexpr JammaBoard kJammaBoard{kPlayers[0], kPlayers[1], true};
constexpr JammaBoard kJamma2Board{kPlayers[2], kPlayers[3], false};

[[nodiscard]] std::optional<JammaBoard> board_of(RoleKind kind) noexcept {
    if (kind == RoleKind::Jamma)
        return kJammaBoard;
    if (kind == RoleKind::Jamma2)
        return kJamma2Board;
    return std::nullopt;
}

constexpr HeldKeys kTypedKeys = [] {
    HeldKeys s{};
    for (std::uint16_t c = 0; c < EvdevCode::kVirtualBase; ++c)
        s = s.with(EvdevCode{c});
    return s;
}();

[[nodiscard]] std::optional<PlayerIndex> emu_player(KbdEmu mode) noexcept {
    switch (mode) {
        case KbdEmu::Joy0:
            return kPlayers[0];
        case KbdEmu::Joy1:
            return kPlayers[1];
        case KbdEmu::Off:
        case KbdEmu::Mouse:
            break;
    }
    return std::nullopt;
}

void fold_jamma(const InputDevice& d, const JammaBoard& board, PlayerMasks& masks) noexcept {
    const HeldKeys& held = d.held_keys();
    HeldKeys first{};
    HeldKeys second{};
    for (const JammaKey& k : kJammaKeys) {
        if (!board.reads(k) || !held.contains(k.key))
            continue;
        HeldKeys& side = k.side == JammaSide::First ? first : second;
        side = side.with(code_of(k.button));
    }
    JoyMask& a = masks[board.player(JammaSide::First)];
    JoyMask& b = masks[board.player(JammaSide::Second)];
    a = a.with(rules::mask_for(d.joy_map(), first));
    b = b.with(rules::mask_for(d.joy_map(), second));
}

}

bool fold_roles(const InputDevice& d, KbdEmu mode, PlayerMasks& masks) noexcept {
    const RoleKind kind = d.engines().role.kind;
    if (const std::optional<JammaBoard> board = board_of(kind)) {
        fold_jamma(d, *board, masks);
        return true;
    }
    if (kind != RoleKind::None)
        return false;
    if (const std::optional<PlayerIndex> player = emu_player(mode)) {
        const JoyMask typed = rules::mask_for(d.joy_map(), d.held_keys().only(kTypedKeys));
        masks[*player] = masks[*player].with(typed);
    }
    return false;
}

bool role_reads_keys(const InputDevice& d, KbdEmu mode) noexcept {
    const RoleKind kind = d.engines().role.kind;
    if (board_of(kind))
        return true;
    return kind == RoleKind::None && emu_player(mode).has_value();
}

bool role_takes_key(const InputDevice& d, EvdevCode code) noexcept {
    const RoleKind kind = d.engines().role.kind;
    if (kind == RoleKind::KeyboardJoystick)
        return code.is_key();
    const std::optional<JammaBoard> board = board_of(kind);
    if (!board)
        return false;
    return std::ranges::any_of(kJammaKeys, [&](const JammaKey& k) {
        return k.key == code && board->reads(k);
    });
}

}
