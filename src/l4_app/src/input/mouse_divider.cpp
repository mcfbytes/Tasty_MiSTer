// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/input/mouse_divider.h"

#include <chrono>

#include "proto/mouse_delta.h"

namespace mister::app::input {

namespace {
constexpr std::chrono::milliseconds kMouseDivider{15};
}

void MouseDivider::accumulate_emulated(svc::MouseMotion step) noexcept {
    if (step == svc::MouseMotion{})
        return;
    emulated_.dx += step.dx;
    emulated_.dy += step.dy;
    emulated_.wheel += step.wheel;
    mouse_pending_ = true;
}

void MouseDivider::note_buttons(proto::MouseButtons level) noexcept {
    mice_ = level;
    acc_.note_buttons(mice_.with(emulated_buttons_));
}

void MouseDivider::note_emulated_buttons(proto::MouseButtons level) noexcept {
    emulated_buttons_ = level;
    acc_.note_buttons(mice_.with(emulated_buttons_));
}

svc::MouseMotion MouseDivider::take_throttled_() noexcept {
    const svc::MouseThrottle::Split split = throttle_.split(carry_);
    carry_ = split.kept;
    return split.now;
}

std::optional<MouseDivider::Packet> MouseDivider::flush() noexcept {
    const MouseReport md = acc_.take();
    carry_.dx += md.motion.dx;
    carry_.dy += md.motion.dy;
    carry_.wheel += md.motion.wheel;
    if (md.moved || md.button_edge)
        mouse_pending_ = true;
    if (!mouse_pending_)
        return std::nullopt;
    const os::RawMonotonicClock::time_point now = clock_.now();
    const bool due = (now - last_mouse_) > kMouseDivider;
    if (!due && !md.button_edge)
        return std::nullopt;
    svc::MouseMotion motion = take_throttled_();
    motion.dx += emulated_.dx;
    motion.dy += emulated_.dy;
    motion.wheel += emulated_.wheel;
    emulated_ = {};
    last_mouse_ = now;
    mouse_pending_ = false;
    return Packet{motion, md.buttons};
}

}
