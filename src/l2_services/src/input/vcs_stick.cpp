// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/input/vcs_stick.h"

#include <linux/input-event-codes.h>

#include <array>
#include <string_view>

#include "infra/prelude.h"
#include "proto/paddle_pos.h"
#include "proto/spinner_travel.h"

namespace mister::svc::input {

namespace {

constexpr EvdevCode kRedTop{BTN_SOUTH};
constexpr EvdevCode kRedBottom{BTN_EAST};
constexpr EvdevCode kAtari{KEY_HOMEPAGE};
constexpr EvdevCode kBack{KEY_BACK};
constexpr EvdevCode kMenu{KEY_MENU};

struct Button {
    EvdevCode key;
    EvdevCode button;
};

constexpr std::array kButtons{
    Button{kAtari, EvdevCode{BTN_C}},
    Button{kBack, EvdevCode{BTN_NORTH}},
    Button{kMenu, EvdevCode{BTN_WEST}},
};

struct EachWay {
    proto::SpinnerTravel up;
    proto::SpinnerTravel down;
};

constexpr proto::SpinnerTravel kStill{};

constexpr EachWay kTurn{.up = {1024}, .down = {-1024}};
constexpr AbsValue kSeamHigh{700};
constexpr AbsValue kSeamLow{300};
constexpr EachWay kLatch{.up = {6}, .down = {-6}};
constexpr EachWay kLatched{.up = {1}, .down = {-1}};
constexpr EachWay kSwitch{.up = {30}, .down = {-30}};
constexpr DialLevel kTop{511};
constexpr proto::PaddlePos::Range kLevelRange = proto::PaddlePos::Range::from(0).to(kTop.v).value();

constexpr std::string_view kDialOn = "Spinner: Enabled";
constexpr std::string_view kDialOff = "Spinner: Disabled";

struct DialStep {
    AbsValue from;
    AbsValue to;

    [[nodiscard]] constexpr proto::SpinnerTravel travel() const noexcept {
        const proto::SpinnerTravel straight = to.travel_from(from);
        if (from > kSeamHigh && to < kSeamLow)
            return straight.plus(kTurn.up);
        if (from < kSeamLow && to > kSeamHigh)
            return straight.plus(kTurn.down);
        return straight;
    }
};

}

EvdevCode VcsStick::button_of(EvdevCode key) noexcept {
    for (const Button& b : kButtons)
        if (b.key == key)
            return b.button;
    return key;
}

void VcsStick::note_key(EvdevCode key, bool pressed) noexcept {
    if (key == kRedTop)
        held_.top = pressed;
    if (key == kRedBottom)
        held_.bottom = pressed;
    if (key == kAtari)
        held_.atari = pressed;
    if (key == kBack)
        held_.back = pressed;
    if (key == kMenu)
        held_.menu = pressed;
}

DialReport VcsStick::turn(AbsValue at) noexcept {
    if (!prev_)
        prev_ = at;
    proto::SpinnerTravel moved = DialStep{.from = *prev_, .to = at}.travel();
    if (latch_) {
        const bool against = *latch_ == Way::Up ? moved < kStill : moved > kStill;
        if (against)
            latch_.reset();
    } else if (moved >= kLatch.up) {
        latch_ = Way::Up;
        moved = kLatched.up;
    } else if (moved <= kLatch.down) {
        latch_ = Way::Down;
        moved = kLatched.down;
    }
    if (!latch_ || moved.none())
        return DialReport{};
    prev_ = at;
    if (held_.gesture() && (on_ ? moved < kSwitch.down : moved > kSwitch.up)) {
        on_ = !on_;
        notice_owed_ = true;
    }
    if (!on_)
        return DialReport{};
    level_ = level_.turned(moved, kTop);
    const proto::SpinnerTravel doubled = half_.plus(moved);
    half_ = doubled.half_rest();
    return DialReport{}.with_paddle(level_.on(kLevelRange)).with_spin(doubled.halved());
}

std::optional<InputNotice> VcsStick::take_notice() noexcept {
    if (!notice_owed_)
        return std::nullopt;
    notice_owed_ = false;
    InputNotice n{.kind = InputNoticeKind::DialMode, .text = {}};
    (void)n.text.assign(on_ ? kDialOn : kDialOff);
    return n;
}

}
