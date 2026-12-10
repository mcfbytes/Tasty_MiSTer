// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/input/mouse_emu.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>

#include "svc/input/input_device.h"
#include "svc/input/sys_button.h"

namespace mister::app::input {

namespace {

using svc::input::kSysMsBtnEmu;
using svc::input::kSysMsBtnL;
using svc::input::kSysMsBtnM;
using svc::input::kSysMsBtnR;
using svc::input::kSysMsDown;
using svc::input::kSysMsLeft;
using svc::input::kSysMsRight;
using svc::input::kSysMsUp;
using svc::input::kSysOsdKtgl;
using svc::input::SysButton;

constexpr svc::MouseMotion kRightStep{10, 0, 0};
constexpr svc::MouseMotion kLeftStep{-10, 0, 0};
constexpr svc::MouseMotion kDownStep{0, 10, 0};
constexpr svc::MouseMotion kUpStep{0, -10, 0};
constexpr svc::MouseMotion kSniperReach{2, 2, 0};
constexpr std::chrono::milliseconds kPace{20};

struct MouseWord {
    SysButton word;
    svc::MouseMotion step{};
    proto::MouseButtons button{};
};

constexpr std::array<MouseWord, 7> kMouseWords{{
    {kSysMsRight, kRightStep, {}},
    {kSysMsLeft, kLeftStep, {}},
    {kSysMsDown, kDownStep, {}},
    {kSysMsUp, kUpStep, {}},
    {kSysMsBtnL, {}, proto::MouseButtons::nth(0)},
    {kSysMsBtnR, {}, proto::MouseButtons::nth(1)},
    {kSysMsBtnM, {}, proto::MouseButtons::nth(2)},
}};

}

void MouseEmu::set_rules(svc::input::PointerRules rules) noexcept {
    rules_ = rules;
}

bool MouseEmu::on_report(
    const svc::input::InputDevice& d,
    svc::input::KbdEmu mode,
    bool osd_visible
) noexcept {
    if (mode != mode_) {
        mode_ = mode;
        enabled_ = true;
        sniper_ = false;
        release_();
    }
    if (mode != svc::input::KbdEmu::Mouse)
        return false;

    if (osd_visible) {
        release_();
        return false;
    }
    const svc::input::DeviceReport& r = d.report();
    bool took = false;
    for (std::size_t i = 0; i < r.keys.count(); ++i) {
        const svc::input::KeyEvent e = r.keys.at(i);
        if (!e.code.is_key())
            continue;
        if (take_(d.sys_map(), e))
            took = true;
    }
    return took;
}

bool MouseEmu::take_(const svc::input::SysWords& sys, svc::input::KeyEvent e) noexcept {
    const svc::input::PackedKeys key = svc::input::PackedKeys::lone(e.code);
    if (enabled_) {
        for (const MouseWord& w : kMouseWords) {
            if (sys[w.word] != key)
                continue;
            if (w.step.dx != 0) {
                held_.dx = e.pressed ? w.step.dx : 0;
            } else if (w.step.dy != 0) {
                held_.dy = e.pressed ? w.step.dy : 0;
            } else {
                buttons_ = e.pressed ? buttons_.with(w.button) : buttons_.without(w.button);
            }
            return true;
        }
        if (sys[kSysMsBtnEmu] == key) {
            sniper_ = e.pressed;
            return true;
        }
    }
    if (sys[kSysOsdKtgl] != key)
        return false;
    if (e.pressed && !toggle_down_) {
        enabled_ = !enabled_;
        release_();
    }
    toggle_down_ = e.pressed;
    return true;
}

void MouseEmu::release_() noexcept {
    held_ = {};
    buttons_ = {};
    next_step_.reset();
}

std::optional<svc::MouseMotion> MouseEmu::tick(os::RawMonotonicClock::time_point now) noexcept {
    if (held_ == svc::MouseMotion{}) {
        next_step_.reset();
        return std::nullopt;
    }
    if (next_step_ && now < *next_step_)
        return std::nullopt;
    next_step_ = now + kPace;
    if (sniper_ == rules_.sniper)
        return held_;
    return svc::MouseMotion{
        std::clamp(held_.dx, -kSniperReach.dx, kSniperReach.dx),
        std::clamp(held_.dy, -kSniperReach.dy, kSniperReach.dy),
        0
    };
}

infra::ParkTimeout MouseEmu::bound(os::RawMonotonicClock::time_point now) const noexcept {
    if (held_ == svc::MouseMotion{})
        return infra::kForever;
    if (!next_step_)
        return infra::kNoWait;
    return infra::park_timeout_for(
        *next_step_ - now,
        std::chrono::duration_cast<infra::ParkTimeout>(kPace)
    );
}

}
