// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/input/chord_capture.h"

#include <linux/input-event-codes.h>

#include <cstddef>
#include <span>

#include "svc/input/input_device.h"
#include "svc/input/input_service.h"
#include "svc/input/key_event.h"
#include "svc/input/player_slots.h"
#include "svc/input/quirk_id.h"
#include "svc/input/sys_button.h"

namespace mister::app::input {

namespace {

constexpr svc::EvdevRun kMouseButtons{svc::EvdevCode{BTN_MOUSE}, svc::EvdevCode{BTN_JOYSTICK - 1}};

bool is_pointer_button(const svc::input::InputDevice& d, svc::EvdevCode code) noexcept {
    return kMouseButtons.place_of(code) && d.quirk() != svc::input::QuirkId::LightGunMouse;
}

}

void ChordCapture::begin_batch(
    const CaptureArm& arm,
    const svc::input::InputService& svc
) noexcept {
    armed_ = arm.armed && arm.mode == CaptureMode::Chord && arm.token != CaptureToken::kNone;
    if (!armed_ && kept_.empty() && unseen_.empty())
        return;
    down_ = svc.held_key_level();
    kept_ = kept_.only(down_);
    if (down_.empty())
        unseen_ = {};
    if (!armed_ || token_ == arm.token)
        return;
    token_ = arm.token;
    chord_ = CapturedChord{};
    device_ = svc::KeyHash{};
    touched_ = svc::KeyHash{};
}

bool ChordCapture::takes(const svc::input::InputDevice& d) const noexcept {
    return (armed_ || !kept_.empty() || !unseen_.empty()) && !d.is_mouse();
}

bool ChordCapture::hides_rule_edge_(const svc::input::KeyEvent& e) noexcept {
    const bool kept = kept_.contains(e.code);
    if (e.pressed) {
        const bool hidden = armed_ || kept;
        unseen_ = hidden ? unseen_.with_or_unchanged(e.code) : unseen_.without_or_unchanged(e.code);
        return hidden;
    }
    const bool hidden = kept || unseen_.contains(e.code);
    unseen_ = unseen_.without_or_unchanged(e.code);
    return hidden;
}

svc::input::DeviceReport ChordCapture::take(
    const svc::input::InputDevice& d,
    svc::JoyMask prev_menu
) noexcept {
    const svc::input::DeviceReport& in = d.report();
    svc::input::DeviceReport out = in;
    out.keys = {};
    if (armed_) {
        out.osd_makes = 0;
        out.osd_breaks = 0;
    }
    for (std::size_t i = 0; i < in.keys.count(); ++i) {
        const svc::input::KeyEvent e = in.keys.at(i);

        if (i >= in.own_keys) {
            if (!hides_rule_edge_(e))
                out.keys.push(e);
            continue;
        }
        if (is_pointer_button(d, e.code)) {
            out.keys.push(e);
            continue;
        }
        if (armed_ && !touched_.is_bound())
            touched_ = svc::input::PlayerSlots::hash_of(d.identity());
        const bool kept = kept_.contains(e.code);
        if (!e.pressed) {
            down_ = down_.without_or_unchanged(e.code);
            kept_ = kept_.without_or_unchanged(e.code);
            if (armed_ && !chord_.pressed().empty())
                chord_.closed = true;

            if (!kept || !armed_)
                out.keys.push(e);
            continue;
        }
        const bool repeat = down_.contains(e.code);
        down_ = down_.with_or_unchanged(e.code);
        if (!armed_) {
            if (!kept)
                out.keys.push(e);
            continue;
        }
        if (repeat)
            continue;
        kept_ = kept_.with_or_unchanged(e.code);
        if (!chord_.closed)
            record_(d, e.code);
    }

    out.menu_buttons = armed_ ? in.menu_buttons.only(prev_menu)
                              : in.menu_buttons.without(d.menu_buttons_of(kept_));
    return out;
}

void ChordCapture::record_(const svc::input::InputDevice& d, svc::EvdevCode code) noexcept {
    const std::size_t held = chord_.pressed().size();
    if (held == 0)
        device_ = svc::input::PlayerSlots::hash_of(d.identity());
    if (held < chord_.codes.size()) {
        chord_.codes[held] = code;
    } else {
        chord_.codes.back() = code;
    }
    chord_.hold = ChordHold::None;
    if (held != 0)
        return;
    if (d.sys_map()[svc::input::kSysBtnMenuFunc].lo == code) {
        chord_.hold = ChordHold::Ok;
    } else if (d.report().osd_makes != 0) {
        chord_.hold = ChordHold::Menu;
    }
}

}
