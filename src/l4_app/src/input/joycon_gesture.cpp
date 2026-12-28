// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/input/joycon_gesture.h"

#include <span>

#include "infra/opt_ref.h"
#include "svc/input/input_device.h"
#include "svc/input/input_service.h"
#include "svc/input/joycon_half.h"
#include "svc/input/player_slots.h"

namespace mister::app::input {

using svc::input::InputDevice;
using svc::input::JoyConAsk;
using svc::input::JoyConHold;
using svc::input::JoyConSide;

namespace {

[[nodiscard]] bool asks(const InputDevice& d) noexcept {
    return d.engines().joycon && d.engines().joycon->asks();
}

}

std::optional<JoyConAsk> JoyConGesture::asked_now_() const noexcept {
    const auto hash = [](const InputDevice& d) {
        return svc::input::PlayerSlots::hash_of(d.identity());
    };
    infra::OptRef<const InputDevice> left{};
    infra::OptRef<const InputDevice> right{};
    const std::span<const InputDevice> devices = svc_.devices();
    for (const InputDevice& d : devices) {
        if (!asks(d))
            continue;
        if (const auto mate = d.facts().joycon_mate) {
            const infra::OptRef<const InputDevice> other = mate->among(devices);
            if (other && asks(*other))
                return JoyConAsk{hash(d), hash(d), JoyConHold::Alone};
            continue;
        }
        auto& half = d.engines().joycon->side() == JoyConSide::Left ? left : right;
        if (!half)
            half = infra::OptRef<const InputDevice>{d};
    }
    if (!left || !right)
        return std::nullopt;
    return JoyConAsk{hash(*left), hash(*right), JoyConHold::Joined};
}

void JoyConGesture::on_report(const InputDevice& d) noexcept {
    TASTY_SEAT_BODY(JoyConGesture);
    if (!cell_ || !d.engines().joycon)
        return;
    const std::optional<JoyConAsk> ask = asked_now_();
    if (ask && !asked_) {
        cell_->publish(*ask);
        rebuild_.request();
    }
    asked_ = ask.has_value();
}

}
