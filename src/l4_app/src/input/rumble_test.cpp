// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/input/rumble_test.h"

#include <cstddef>

#include "app/input/rumble_relay.h"
#include "hal/types.h"
#include "svc/input/input_device.h"
#include "svc/input/key_event.h"
#include "svc/input/packed_keys.h"
#include "svc/input/sys_button.h"

namespace mister::app::input {

namespace {

constexpr hal::LinkWord kWeakMotor{0x00FF};
constexpr hal::LinkWord kStrongMotor{0xFF00};

}

void RumbleTest::on_report(
    const svc::input::InputDevice& d,
    svc::PlayerIndex player,
    RumbleRelay& relay,
    svc::input::IRumbleOut& out
) noexcept {
    TASTY_SEAT_BODY(RumbleTest);
    const auto hand = hands_.find(player);
    if (!hand)
        return;
    const svc::input::SysWords& map = d.sys_map();
    const auto turn = [&](hal::LinkWord motor, bool on) {
        if (on && !hand->armed)
            return;
        const hal::LinkWord now = relay.last_applied(player);
        relay.on_level(player, on ? now.with(motor) : now.without(motor), out);
        hand->driven = hand->driven || on;
    };
    const svc::input::KeyEventBatch& keys = d.report().keys;
    for (std::size_t i = 0; i < keys.count(); ++i) {
        const svc::input::KeyEvent e = keys.at(i);
        if (e.code == map[svc::input::kSysBtnL].lo)
            hand->armed = e.pressed;
        if (e.code == map[svc::input::kSysBtnX].lo)
            turn(kWeakMotor, e.pressed);
        if (e.code == map[svc::input::kSysBtnY].lo)
            turn(kStrongMotor, e.pressed);
    }
}

void RumbleTest::stop(RumbleRelay& relay, svc::input::IRumbleOut& out) noexcept {
    TASTY_SEAT_BODY(RumbleTest);
    for (const svc::PlayerIndex p : svc::kPlayers) {
        if (hands_[p].driven)
            relay.on_level(p, hal::LinkWord{}, out);
        hands_[p] = Hand{};
    }
}

}
