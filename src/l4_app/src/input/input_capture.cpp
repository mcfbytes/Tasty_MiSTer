// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/input/input_capture.h"

#include <algorithm>
#include <cstddef>
#include <optional>

#include "app/input/axis_level.h"
#include "svc/input/axis_cal.h"
#include "svc/input/device_identity.h"
#include "svc/input/input_device.h"
#include "svc/input/input_service.h"
#include "svc/input/player_slots.h"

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
    if (const auto a = arm_reader_.take_if_changed(arm_cell_))
        arm_ = *a;
    streaming_ = frame_cell_
        && arm_.armed
        && arm_.mode == CaptureMode::Stream
        && arm_.token != CaptureToken::kNone
        && arm_.device.is_bound();

    const std::optional<svc::KeyHash> held = streaming_ ? std::optional<svc::KeyHash>{arm_.device}
                                                        : std::nullopt;
    const bool owed = svc_.hold_out(held);
    if (!streaming_ || frame_.token == arm_.token)
        return owed;
    frame_ = CaptureFrame{};
    frame_.token = arm_.token;
    frame_.device = arm_.device;
    return owed;
}

bool InputCapture::streams(const svc::input::InputDevice& d) const noexcept {
    return streaming_ && svc::input::PlayerSlots::hash_of(d.identity()) == arm_.device;
}

void InputCapture::note_frame(const svc::input::InputDevice& d) noexcept {
    const svc::input::DeviceReport& r = d.report();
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
    if (!streaming_)
        return;
    for (std::optional<FrameAxis>& a : frame_.axes)
        a.reset();
    frame_.aim.reset();
    bool present = false;
    for (const svc::input::InputDevice& d : svc_.devices()) {
        if (svc::input::PlayerSlots::hash_of(d.identity()) != arm_.device)
            continue;
        present = true;
        list_axes(frame_, d);
        if (d.engines().gun.is_gun())
            frame_.aim = d.engines().gun.aim();
    }
    if (!present)
        frame_.held.fill(svc::EvdevCode{});
    frame_.state = present ? FrameState::Live : FrameState::Lost;
    frame_cell_->publish(frame_);
}

bool InputCapture::answer(const svc::input::InputDevice& d, svc::DeviceSlot slot) {
    if (!arm_.armed || arm_.mode == CaptureMode::Stream)
        return false;
    if (arm_.token == CaptureToken{} || arm_.token == served_)
        return false;

    const bool want_key = arm_.mode == CaptureMode::OneKey;
    const svc::input::DeviceReport& r = d.report();
    for (std::size_t i = 0; i < r.keys.count(); ++i) {
        const svc::input::KeyEvent e = r.keys.at(i);
        if (!e.pressed || e.code.is_key() != want_key)
            continue;
        const svc::input::DeviceIdentity& id = d.identity();
        CaptureHit hit{};
        hit.token = arm_.token;
        hit.unique_hash = id.unique_hash;
        hit.key = svc::input::PlayerSlots::hash_of(id);

        hit.code = want_key ? d.engines().keys.source_of(e.code) : e.code;
        hit.device_ordinal = slot;
        hit.mod = d.mod();
        hit.unique_filenames = id.unique_filenames;
        hit.vid = id.vid;
        hit.pid = id.pid;
        (void)hit.id.assign(id.id);
        hit.id_clipped = hit.id.clipped();
        hit_cell_.publish(hit);
        served_ = arm_.token;
        return true;
    }
    return false;
}

}
