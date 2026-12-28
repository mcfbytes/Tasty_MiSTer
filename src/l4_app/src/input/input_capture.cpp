// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/input/input_capture.h"

#include <linux/input-event-codes.h>

#include <algorithm>
#include <cstddef>
#include <optional>

#include "app/input/axis_level.h"
#include "app/input/menu_code.h"
#include "svc/input/axis_cal.h"
#include "svc/input/device_identity.h"
#include "svc/input/input_device.h"
#include "svc/input/input_service.h"
#include "svc/input/player_slots.h"
#include "svc/input/quirk_id.h"

namespace mister::app::input {

namespace {

bool frame_holds(const CaptureFrame& f, svc::EvdevCode code) noexcept {
    for (const svc::EvdevCode held : f.held) {
        if (held.is_unset())
            return false;
        if (held == code)
            return true;
    }
    return false;
}

void frame_hold(CaptureFrame& f, svc::EvdevCode code) noexcept {
    for (svc::EvdevCode& held : f.held) {
        if (!held.is_unset())
            continue;
        held = code;
        return;
    }
}

void frame_release(CaptureFrame& f, svc::EvdevCode code) noexcept {
    const auto end = std::find_if(f.held.begin(), f.held.end(), [](svc::EvdevCode c) noexcept {
        return c.is_unset();
    });
    const auto at = std::find(f.held.begin(), end, code);
    if (at == end)
        return;
    std::move(at + 1, end, at);
    *(end - 1) = svc::EvdevCode{};
}

AxisLevel edge_level(
    const CaptureFrame& f,
    svc::EvdevCode axis,
    const svc::input::AxisCal& cal
) noexcept {
    if (frame_holds(f, axis.key_emu_min()))
        return AxisLevel::of(cal.min, cal);
    if (frame_holds(f, axis.key_emu_max()))
        return AxisLevel::of(cal.max, cal);
    return AxisLevel{};
}

void list_axes(CaptureFrame& f, const svc::input::InputDevice& d) noexcept {
    constexpr std::uint16_t kAxisCodes{svc::input::kAxisCount};
    auto room = std::ranges::find_if(f.axes, [](const auto& a) { return !a.has_value(); });
    for (std::uint16_t c = 0; c < kAxisCodes && room != f.axes.end(); ++c) {
        const svc::EvdevCode code{c};
        const svc::input::AxisCal& cal = d.axis(code);
        if (!cal.spans())
            continue;
        *room++ = FrameAxis{code, edge_level(f, code, cal)};
    }
}

CaptureSource source_of(const svc::input::InputDevice& d, svc::EvdevCode code) noexcept {
    const std::optional<svc::EvdevCode> axis = code.emu_axis();
    if (!axis)
        return CaptureSource::Button;
    if (d.axis(*axis).hat())
        return CaptureSource::Hat;
    const bool paddle = *axis == svc::EvdevCode{ABS_RUDDER} || *axis == svc::EvdevCode{ABS_WHEEL};
    return paddle && !svc::input::quirk_traits(d.quirk()).wheel ? CaptureSource::Paddle
                                                                : CaptureSource::Stick;
}

}

InputCapture::InputCapture(
    svc::input::InputService& svc,
    const CaptureArmCell& arm,
    CaptureHitCell& hit,
    infra::OptRef<CaptureFrameCell> frame
) noexcept
    : svc_(svc),
      arm_cell_(arm),
      hit_cell_(hit),
      frame_cell_(frame) {}

bool InputCapture::begin_batch() noexcept {
    if (const auto a = arm_reader_.take_if_changed(arm_cell_)) {
        if (a->token != arm_.token) {
            latched_.reset();
            menu_held_.reset();
        }
        arm_ = *a;
    }
    const bool locked = arm_.mode == CaptureMode::Stream && arm_.device.is_bound();
    streaming_ = frame_cell_
        && arm_.armed
        && (locked || arm_.mode == CaptureMode::Guns)
        && arm_.token != CaptureToken::kNone;

    const std::optional<svc::KeyHash> held = streaming_ && locked
        ? std::optional<svc::KeyHash>{arm_.device}
        : std::nullopt;
    const bool owed = svc_.hold_out(held);
    chord_.begin_batch(arm_, svc_);
    if (!streaming_ || frame_.token == arm_.token)
        return owed;
    frame_ = CaptureFrame{};
    frame_.token = arm_.token;
    frame_.device = arm_.device;
    return owed;
}

bool InputCapture::streams(const svc::input::InputDevice& d) const noexcept {
    if (!streaming_)
        return false;
    if (arm_.mode == CaptureMode::Guns)
        return d.engines().gun.is_gun();
    return svc::input::PlayerSlots::hash_of(d.identity()) == arm_.device;
}

void InputCapture::note_frame(const svc::input::InputDevice& d) noexcept {

    const bool pulled = frame_.aim && frame_.aim->trigger;
    if (arm_.mode == CaptureMode::Guns && !pulled) {
        const svc::KeyHash gun = svc::input::PlayerSlots::hash_of(d.identity());
        if (gun != frame_.device)
            frame_.aim.reset();
        frame_.device = gun;
    }
    const svc::input::DeviceReport& r = d.report();

    if (r.gun_aimed && svc::input::PlayerSlots::hash_of(d.identity()) == frame_.device)
        frame_.aim = frame_.aim.value_or(svc::input::GunPoint{}).aimed_at(d.engines().gun.aim());
    for (std::size_t i = 0; i < r.keys.count(); ++i) {
        const svc::input::KeyEvent e = r.keys.at(i);
        if (!e.pressed) {
            frame_release(frame_, e.code);
            continue;
        }
        if (frame_holds(frame_, e.code))
            continue;
        frame_.presses.add();
        frame_.last_press = e.code;
        frame_hold(frame_, e.code);
    }
}

void InputCapture::publish_frame() noexcept {
    if (chord_.armed())
        publish_chord_();
    if (!streaming_)
        return;
    for (std::optional<FrameAxis>& a : frame_.axes)
        a.reset();
    std::optional<svc::input::GunPoint> gun{};
    bool present = false;
    for (const svc::input::InputDevice& d : svc_.devices()) {
        if (svc::input::PlayerSlots::hash_of(d.identity()) != frame_.device)
            continue;
        present = true;
        list_axes(frame_, d);
        if (!d.engines().gun.is_gun())
            continue;
        const svc::input::GunPoint aim = d.engines().gun.aim();
        gun = gun ? gun->joined(aim) : aim;
    }

    if (gun && frame_.aim)
        gun = gun->aimed_at(*frame_.aim);
    frame_.aim = gun;
    if (!present)
        frame_.held.fill(svc::EvdevCode{});
    frame_.state = present ? FrameState::Live : FrameState::Lost;
    frame_cell_->publish(frame_);
}

CaptureHit InputCapture::hit_of_(
    const svc::input::InputDevice& d,
    svc::DeviceSlot slot,
    svc::EvdevCode code
) const {
    const svc::input::DeviceIdentity& id = d.identity();
    CaptureHit hit{};
    hit.token = arm_.token;
    hit.unique_hash = id.unique_hash;
    hit.key = svc::input::PlayerSlots::hash_of(id);
    hit.code = code;
    hit.source = source_of(d, code);
    hit.device_ordinal = slot;
    hit.mod = d.mod();
    hit.as_joystick = d.engines().role.is_keyboard_joystick();
    hit.unique_filenames = id.unique_filenames;
    hit.vid = id.vid;
    hit.pid = id.pid;
    (void)hit.id.assign(id.id);
    hit.id_clipped = hit.id.clipped();
    return hit;
}

void InputCapture::publish_chord_() noexcept {
    if (!frame_cell_)
        return;
    if (frame_.token == arm_.token
        && frame_.chord == chord_.chord()
        && frame_.touched == chord_.touched())
        return;
    frame_ = CaptureFrame{};
    frame_.token = arm_.token;
    frame_.device = chord_.device();
    frame_.chord = chord_.chord();
    frame_.touched = chord_.touched();
    frame_cell_->publish(frame_);
}

bool InputCapture::answer(const svc::input::InputDevice& d, svc::DeviceSlot slot) {
    if (!arm_.armed || !answers_once(arm_.mode))
        return false;
    if (svc::input::quirk_traits(d.quirk()).pdsp)
        return false;
    if (arm_.token == CaptureToken{} || arm_.token == served_)
        return false;
    if (arm_.mode == CaptureMode::DefineCore && (menu_held_ || d.report().osd_makes > 0))
        return answer_menu_(d, slot);
    if (latches_())
        return answer_latched_(d, slot);

    const bool want_key = arm_.mode == CaptureMode::OneKey;
    const svc::input::DeviceReport& r = d.report();
    for (std::size_t i = 0; i < r.keys.count(); ++i) {
        const svc::input::KeyEvent e = r.keys.at(i);
        if (!e.pressed || e.code.is_key() != want_key)
            continue;

        CaptureHit hit = hit_of_(d, slot, want_key ? d.engines().keys.source_of(e.code) : e.code);
        hit.typed = menu_code(e.code);
        hit_cell_.publish(hit);
        served_ = arm_.token;
        return true;
    }
    return false;
}

bool InputCapture::answer_latched_(const svc::input::InputDevice& d, svc::DeviceSlot slot) {
    const svc::input::DeviceReport& r = d.report();
    for (std::size_t i = 0; i < r.keys.count(); ++i) {
        const svc::input::KeyEvent e = r.keys.at(i);
        if (!latched_) {
            if (e.pressed && !e.code.is_key())
                latched_ = hit_of_(d, slot, e.code);
            continue;
        }
        if (slot != latched_->device_ordinal)
            continue;
        if (e.pressed) {
            if (e.code != latched_->code)
                latched_->second = e.code;
        } else if (e.code == latched_->code) {
            hit_cell_.publish(*latched_);
            latched_.reset();
            served_ = arm_.token;
            return true;
        }
    }
    return false;
}

bool InputCapture::answer_menu_(const svc::input::InputDevice& d, svc::DeviceSlot slot) {
    const svc::input::DeviceReport& r = d.report();
    bool published = false;
    if (!menu_held_) {
        latched_.reset();
        menu_held_ = slot;
        publish_menu_(d, slot, CaptureKind::MenuDown);
        published = true;
    }
    if (*menu_held_ == slot && r.osd_breaks > 0) {
        publish_menu_(d, slot, CaptureKind::MenuUp);
        menu_held_.reset();
        served_ = arm_.token;
        published = true;
    }
    return published;
}

void InputCapture::publish_menu_(
    const svc::input::InputDevice& d,
    svc::DeviceSlot slot,
    CaptureKind kind
) {
    CaptureHit hit = hit_of_(d, slot, svc::EvdevCode{});
    hit.kind = kind;
    hit_cell_.publish(hit);
}

}
