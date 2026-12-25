// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/input/key_layer.h"

#include <linux/input-event-codes.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "infra/byte_view.h"
#include "svc/config_snapshot.h"
#include "svc/input/button_map.h"
#include "svc/input/device_facts.h"
#include "svc/input/map_store.h"

namespace mister::svc::input {

static_assert(
    map_spec(MapKind::Keyboard).bytes == KeyRemap::kCodes,
    "kbd_<id>.map stores one byte per keyboard code"
);
static_assert(KeyRemap::kCodes == EvdevCode::kVirtualBase, "every keyboard key is one stored byte");

namespace {

using CodeSwap = KeyRemap::Refresh;

[[nodiscard]] constexpr std::optional<EvdevCode> swap_of(
    std::span<const CodeSwap> table,
    EvdevCode code
) noexcept {
    for (const CodeSwap& row : table) {
        if (row.from == code)
            return row.to;
    }
    return std::nullopt;
}

inline constexpr auto kChatpadShift = std::to_array<CodeSwap>({
    {EvdevCode{KEY_1}, EvdevCode{KEY_F1}},
    {EvdevCode{KEY_2}, EvdevCode{KEY_F2}},
    {EvdevCode{KEY_3}, EvdevCode{KEY_F3}},
    {EvdevCode{KEY_4}, EvdevCode{KEY_F4}},
    {EvdevCode{KEY_5}, EvdevCode{KEY_F5}},
    {EvdevCode{KEY_6}, EvdevCode{KEY_F6}},
    {EvdevCode{KEY_7}, EvdevCode{KEY_F7}},
    {EvdevCode{KEY_8}, EvdevCode{KEY_F8}},
    {EvdevCode{KEY_9}, EvdevCode{KEY_F9}},
    {EvdevCode{KEY_0}, EvdevCode{KEY_F10}},
    {EvdevCode{KEY_BACKSPACE}, EvdevCode{KEY_DELETE}},
    {EvdevCode{KEY_Q}, EvdevCode{KEY_HOME}},
    {EvdevCode{KEY_W}, EvdevCode{KEY_UP}},
    {EvdevCode{KEY_E}, EvdevCode{KEY_END}},
    {EvdevCode{KEY_R}, EvdevCode{KEY_PAGEUP}},
    {EvdevCode{KEY_I}, EvdevCode{KEY_INSERT}},
    {EvdevCode{KEY_O}, EvdevCode{KEY_F11}},
    {EvdevCode{KEY_P}, EvdevCode{KEY_F12}},
    {EvdevCode{KEY_ENTER}, EvdevCode{KEY_ESC}},
    {EvdevCode{KEY_A}, EvdevCode{KEY_LEFT}},
    {EvdevCode{KEY_S}, EvdevCode{KEY_DOWN}},
    {EvdevCode{KEY_D}, EvdevCode{KEY_RIGHT}},
    {EvdevCode{KEY_F}, EvdevCode{KEY_PAGEDOWN}},
    {EvdevCode{KEY_SPACE}, EvdevCode{KEY_TAB}},
    {EvdevCode{KEY_UP}, EvdevCode{KEY_PAGEUP}},
    {EvdevCode{KEY_LEFT}, EvdevCode{KEY_HOME}},
    {EvdevCode{KEY_RIGHT}, EvdevCode{KEY_END}},
    {EvdevCode{KEY_DOWN}, EvdevCode{KEY_PAGEDOWN}},
});

inline constexpr auto kKeyrahFixed = std::to_array<CodeSwap>({
    {EvdevCode{KEY_NUMLOCK}, EvdevCode{KEY_F13}},
    {EvdevCode{KEY_SCROLLLOCK}, EvdevCode{KEY_F14}},
    {EvdevCode{KEY_INSERT}, EvdevCode{KEY_F16}},
});

inline constexpr auto kKeyrahFn = std::to_array<CodeSwap>({
    {EvdevCode{KEY_KPSLASH}, EvdevCode{KEY_PAUSE}},
    {EvdevCode{KEY_KPASTERISK}, EvdevCode{KEY_PRINT}},
    {EvdevCode{KEY_LEFT}, EvdevCode{KEY_HOME}},
    {EvdevCode{KEY_RIGHT}, EvdevCode{KEY_END}},
    {EvdevCode{KEY_UP}, EvdevCode{KEY_PAGEUP}},
    {EvdevCode{KEY_DOWN}, EvdevCode{KEY_PAGEDOWN}},
    {EvdevCode{KEY_F1}, EvdevCode{KEY_F11}},
    {EvdevCode{KEY_F2}, EvdevCode{KEY_F12}},
    {EvdevCode{KEY_F3}, EvdevCode{KEY_F17}},
    {EvdevCode{KEY_F4}, EvdevCode{KEY_F18}},
    {EvdevCode{KEY_F5}, EvdevCode{KEY_F19}},
    {EvdevCode{KEY_F6}, EvdevCode{KEY_F20}},
    {EvdevCode{KEY_1}, EvdevCode{KEY_KP1}},
    {EvdevCode{KEY_2}, EvdevCode{KEY_KP2}},
    {EvdevCode{KEY_3}, EvdevCode{KEY_KP3}},
    {EvdevCode{KEY_4}, EvdevCode{KEY_KP4}},
    {EvdevCode{KEY_5}, EvdevCode{KEY_KP5}},
    {EvdevCode{KEY_6}, EvdevCode{KEY_KP6}},
    {EvdevCode{KEY_7}, EvdevCode{KEY_KP7}},
    {EvdevCode{KEY_8}, EvdevCode{KEY_KP8}},
    {EvdevCode{KEY_9}, EvdevCode{KEY_KP9}},
    {EvdevCode{KEY_0}, EvdevCode{KEY_KP0}},
    {EvdevCode{KEY_MINUS}, EvdevCode{KEY_KPMINUS}},
    {EvdevCode{KEY_EQUAL}, EvdevCode{KEY_KPPLUS}},
    {EvdevCode{KEY_BACKSLASH}, EvdevCode{KEY_KPASTERISK}},
    {EvdevCode{KEY_LEFTBRACE}, EvdevCode{KEY_F13}},
    {EvdevCode{KEY_RIGHTBRACE}, EvdevCode{KEY_F14}},
    {EvdevCode{KEY_DOT}, EvdevCode{KEY_KPDOT}},
    {EvdevCode{KEY_ENTER}, EvdevCode{KEY_KPENTER}},
});

struct DeviceSwaps {
    VidPidPattern ids;
    std::span<const CodeSwap> swaps;
};

inline constexpr auto kPscReceiver = std::to_array<CodeSwap>({
    {EvdevCode{KEY_PLAYPAUSE}, EvdevCode{KEY_MENU}},
    {EvdevCode{KEY_ESC}, EvdevCode{KEY_MENU}},
});

inline constexpr auto kXInputPad = std::to_array<CodeSwap>({
    {EvdevCode{KEY_BACK}, EvdevCode{BTN_SELECT}},
    {EvdevCode{KEY_MENU}, EvdevCode{BTN_MODE}},
    {EvdevCode{KEY_RECORD}, EvdevCode{BTN_Z}},
});

inline constexpr auto kDeviceSwaps = std::to_array<DeviceSwaps>({
    {{Vid{0x054C}, Pid{0x0CDA}}, kPscReceiver},
    {{.vid = Vid{0x045E}}, kXInputPad},
});

inline constexpr EvdevCode kKeyrahFnKey{KEY_102ND};
inline constexpr EvdevCode kKeyReserved{KEY_RESERVED};
inline constexpr EvdevCode kKeyCompose{KEY_COMPOSE};
inline constexpr EvdevCode kKeyRightMeta{KEY_RIGHTMETA};

inline constexpr auto kResetCombos = std::to_array<ResetCombo>({
    ResetCombo::CtrlAltRightAlt,
    ResetCombo::CtrlWinRightWin,
    ResetCombo::CtrlAltDel,
    ResetCombo::KeyrahFirst,
});

}

KeyboardRules parse_keyboard_rules(const ConfigSnapshot& cfg) noexcept {
    KeyboardRules out{};
    const VidPidKey keyrah{cfg.keyrah_mode_ini()};
    if (keyrah != VidPidKey{})
        out.keyrah = keyrah;
    out.menu_as_rgui = cfg.key_menu_as_rgui();
    const std::uint8_t combo = cfg.reset_combo_ini();
    out.reset_combo = combo < kResetCombos.size() ? kResetCombos[combo] : kResetCombos.back();
    const EvdevCode shift = cfg.xbe2_shift();
    if (!shift.is_unset())
        out.xbe2_shift = shift;
    return out;
}

std::optional<EvdevCode> KeyRemap::target(EvdevCode from) const noexcept {
    const std::optional<std::size_t> slot = from.axis_position<kCodes>();
    if (!slot)
        return std::nullopt;
    const EvdevCode mapped{to[*slot]};
    if (mapped.is_unset())
        return std::nullopt;
    return mapped;
}

bool KeyRemap::set(Refresh entry) noexcept {
    const std::optional<std::size_t> slot = entry.from.axis_position<kCodes>();
    const std::optional<std::uint8_t> byte = entry.to.key_byte();
    if (!slot || !byte)
        return false;
    to[*slot] = *byte;
    return true;
}

void KeyRemap::clear(EvdevCode from) noexcept {
    if (const std::optional<std::size_t> slot = from.axis_position<kCodes>())
        to[*slot] = {};
}

bool KeyRemap::empty() const noexcept {
    return to == decltype(to){};
}

Ex<KeyRemap> KeyRemap::decode(const ButtonMap& map) {
    if (map.kind != MapKind::Keyboard || map.blob.size() != kCodes)
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
    KeyRemap out{};
    std::ranges::copy(
        infra::byte_cast<const std::uint8_t>(std::span<const std::byte>{map.blob}),
        out.to.begin()
    );
    return out;
}

ButtonMap KeyRemap::encode() const {
    ButtonMap out{.kind = MapKind::Keyboard, .blob = std::vector<std::byte>(kCodes)};
    std::ranges::copy(std::as_bytes(std::span{to}), out.blob.begin());
    return out;
}

std::optional<KeyRemap> load_key_remap(const MapStore& maps, const DeviceIdentity& id) {
    const Ex<ButtonMap> blob = maps.load(std::string_view{}, id, MapKind::Keyboard, false);
    if (!blob)
        return std::nullopt;
    const Ex<KeyRemap> remap = KeyRemap::decode(*blob);
    if (!remap || remap->empty())
        return std::nullopt;
    return *remap;
}

void KeyLayer::bind(
    const KeyboardRules& rules,
    const DeviceFacts& facts,
    std::optional<KeyRemap> remap
) noexcept {
    remap_ = remap && !remap->empty() ? remap : std::nullopt;
    keyrah_ = rules.keyrah && *rules.keyrah == VidPidKey::of(facts.id.vid, facts.id.pid);
    menu_as_rgui_ = rules.menu_as_rgui;
    const auto own = std::ranges::find_if(kDeviceSwaps, [&](const DeviceSwaps& row) {
        return row.ids.matches(VidPidKey::of(facts.id.vid, facts.id.pid));
    });
    device_swaps_ = own == kDeviceSwaps.end() ? std::span<const CodeSwap>{} : own->swaps;
    shift_code_ = facts.quirk == QuirkId::Shift ? rules.xbe2_shift : std::nullopt;
    shifted_ = false;
    fn_ = Fn::Up;
    menu_tap_ = false;
    made_from_ = {};
}

EvdevCode KeyLayer::translate(EvdevCode code, bool pressed) noexcept {
    menu_tap_ = false;
    if (shift_code_ && code == *shift_code_)
        shifted_ = pressed;
    if (shifted_)
        code = swap_of(kChatpadShift, code).value_or(code);
    code = swap_of(device_swaps_, code).value_or(code);
    const EvdevCode source = code;
    if (remap_)
        code = remap_->target(code).value_or(code);
    if (menu_as_rgui_ && code == kKeyCompose)
        code = kKeyRightMeta;
    if (keyrah_ && code.is_key())
        code = keyrah_translate_(code, pressed);
    if (pressed) {
        if (const std::optional<std::size_t> slot = code.axis_position<KeyRemap::kCodes>())
            made_from_[*slot] = source;
    }
    return code;
}

EvdevCode KeyLayer::source_of(EvdevCode translated) const noexcept {
    const std::optional<std::size_t> slot = translated.axis_position<KeyRemap::kCodes>();
    if (!slot || made_from_[*slot].is_unset())
        return translated;
    return made_from_[*slot];
}

EvdevCode KeyLayer::keyrah_translate_(EvdevCode code, bool pressed) noexcept {
    if (const std::optional<EvdevCode> fixed = swap_of(kKeyrahFixed, code))
        return *fixed;
    if (code == kKeyrahFnKey) {
        menu_tap_ = !pressed && fn_ == Fn::Held;
        fn_ = pressed ? Fn::Held : Fn::Up;
        return kKeyReserved;
    }
    if (fn_ == Fn::Up)
        return code;
    fn_ = Fn::Used;
    return swap_of(kKeyrahFn, code).value_or(code);
}

}
