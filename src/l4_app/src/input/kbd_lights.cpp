// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/input/kbd_lights.h"

#include <array>

namespace mister::app::input {

namespace {

using svc::input::KbdEmu;
using svc::input::LockLed;
using svc::input::LockLeds;

constexpr hal::LinkWord kMarkMask{0xC0};
constexpr hal::LinkWord kMark{0x40};

struct CoreLed {
    LockLed led;
    hal::LinkWord control;
    hal::LinkWord status;
};

constexpr std::array kCoreLeds{
    CoreLed{LockLed::Caps, hal::LinkWord{0x01}, hal::LinkWord{0x02}},
    CoreLed{LockLed::Num, hal::LinkWord{0x04}, hal::LinkWord{0x08}},
    CoreLed{LockLed::Scroll, hal::LinkWord{0x10}, hal::LinkWord{0x20}},
};

[[nodiscard]] LockLeds mode_leds(KbdEmu mode) noexcept {
    switch (mode) {
        case KbdEmu::Joy0:
            return LockLeds::of({LockLed::Num});
        case KbdEmu::Joy1:
            return LockLeds::of({LockLed::Scroll});
        case KbdEmu::Mouse:
            return LockLeds::of({LockLed::Num, LockLed::Scroll});
        case KbdEmu::Off:
            break;
    }
    return LockLeds{};
}

void show(LockLeds& leds, LockLed led, bool on) noexcept {
    if (on)
        leds.insert(led);
    else
        leds.remove(led);
}

}

void KbdLights::on_core_word(hal::LinkWord word) noexcept {
    TASTY_SEAT_BODY(KbdLights);
    core_word_ = word;
}

void KbdLights::on_core_gone() noexcept {
    TASTY_SEAT_BODY(KbdLights);
    core_word_ = hal::LinkWord{};
    guest_caps_.reset();
}

void KbdLights::set_mode(KbdEmu mode) noexcept {
    TASTY_SEAT_BODY(KbdLights);
    mode_ = mode;
}

void KbdLights::set_machine_caps(bool on) noexcept {
    TASTY_SEAT_BODY(KbdLights);
    machine_caps_ = on;
}

void KbdLights::set_guest_caps(std::optional<bool> on) noexcept {
    TASTY_SEAT_BODY(KbdLights);
    guest_caps_ = on;
}

LockLeds KbdLights::host_level_() const noexcept {
    LockLeds out = mode_leds(mode_);
    show(out, LockLed::Caps, machine_caps_);
    return out;
}

LockLeds KbdLights::level() const noexcept {
    LockLeds out = host_level_();
    if (core_word_.masked(kMarkMask) == kMark) {
        for (const CoreLed& l : kCoreLeds)
            if (core_word_.intersects(l.control))
                show(out, l.led, core_word_.intersects(l.status));
    }
    if (guest_caps_)
        show(out, LockLed::Caps, *guest_caps_);
    return out;
}

}
