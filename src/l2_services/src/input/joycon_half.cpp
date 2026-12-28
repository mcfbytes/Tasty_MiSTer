// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/input/joycon_half.h"

#include <linux/input.h>

namespace mister::svc::input {

namespace {

constexpr std::array kDirectionCodes{
    EvdevCode{BTN_DPAD_UP},
    EvdevCode{BTN_DPAD_DOWN},
    EvdevCode{BTN_DPAD_LEFT},
    EvdevCode{BTN_DPAD_RIGHT}
};

struct HatPair {
    EvdevCode axis{};
    std::size_t low = 0;
    std::size_t high = 0;
};

constexpr std::array kHatPairs{
    HatPair{EvdevCode{ABS_HAT0Y}, 0, 1},
    HatPair{EvdevCode{ABS_HAT0X}, 2, 3}
};
constexpr AbsValue kLow{-1};
constexpr AbsValue kHigh{1};

}

AbsValue JoyConHalf::oriented(EvdevCode code, AbsValue value) const noexcept {
    if (joined())
        return value;
    const EvdevCode turned = side_ == JoyConSide::Left ? EvdevCode{ABS_X} : EvdevCode{ABS_RY};
    return code == turned ? value.mirrored_in(AbsValue{}) : value;
}

std::optional<JoyConHalf::HatMove> JoyConHalf::take_direction(
    EvdevCode code,
    bool pressed
) noexcept {
    if (!joined() || side_ != JoyConSide::Left)
        return std::nullopt;
    for (const HatPair& p : kHatPairs) {
        const bool low = code == kDirectionCodes[p.low];
        if (!low && code != kDirectionCodes[p.high])
            continue;
        directions_[low ? p.low : p.high] = pressed;
        if (pressed)
            return HatMove{p.axis, low ? kLow : kHigh};
        if (directions_[p.low])
            return HatMove{p.axis, kLow};
        return HatMove{p.axis, directions_[p.high] ? kHigh : AbsValue{}};
    }
    return std::nullopt;
}

std::optional<JoyConHalf::AskKey> JoyConHalf::ask_key(EvdevCode code) noexcept {

    if (code == EvdevCode{BTN_TL} || code == EvdevCode{BTN_TR})
        return AskKey::Shoulder;
    if (code == EvdevCode{BTN_TL2} || code == EvdevCode{BTN_TR2})
        return AskKey::Trigger;
    if (code == EvdevCode{BTN_THUMBL} || code == EvdevCode{BTN_THUMBR})
        return AskKey::Stick;
    return std::nullopt;
}

void JoyConHalf::note_key(EvdevCode code, bool pressed) noexcept {
    const std::optional<AskKey> key = ask_key(code);
    if (!key)
        return;
    if (pressed)
        asking_.insert(*key);
    else
        asking_.remove(*key);
}

void JoyConHalf::resume_from(const JoyConHalf& before) noexcept {
    if (before.side_ != side_ || before.hold_ != hold_)
        return;
    asking_ = before.asking_;
    directions_ = before.directions_;
}

}
