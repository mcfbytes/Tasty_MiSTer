// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/input/madcatz_stick.h"

#include <linux/input-event-codes.h>

#include <string_view>
#include <utility>

#include "infra/prelude.h"
#include "proto/paddle_pos.h"
#include "proto/spinner_travel.h"

namespace mister::svc::input {

namespace {

constexpr EvdevCode kThumb{BTN_THUMBR};
constexpr EvdevCode kGuide{BTN_MODE};
constexpr proto::SpinnerTravel kStepUp{4};
constexpr proto::SpinnerTravel kStepDown{-4};

constexpr DialLevel kTop{256};
constexpr proto::PaddlePos::Range kLevelRange = proto::PaddlePos::Range::from(0).to(255).value();

}

bool MadCatzStick::takes_key(EvdevCode key, bool pressed) noexcept {
    if (key == kThumb)
        thumb_ = pressed;
    if (key != kGuide)
        return false;
    if (!pressed)
        return std::exchange(guide_taken_, false);
    if (!thumb_ || osd_up_)
        return false;
    switch (mode_) {
        case HatMode::Pad:
            mode_ = HatMode::Paddle;
            break;
        case HatMode::Paddle:
            mode_ = HatMode::Spinner;
            break;
        case HatMode::Spinner:
            mode_ = HatMode::Pad;
            break;
    }
    guide_taken_ = true;
    notice_owed_ = true;
    return true;
}

DialReport MadCatzStick::hat(AbsValue at) noexcept {
    if (at == AbsValue{})
        return DialReport{};
    if (mode_ == HatMode::Spinner)
        return DialReport{}.with_spin(at.travel_from(AbsValue{}));
    level_ = level_.turned(at > AbsValue{} ? kStepUp : kStepDown, kTop);
    return DialReport{}.with_paddle(level_.on(kLevelRange));
}

std::optional<InputNotice> MadCatzStick::take_notice() noexcept {
    if (!notice_owed_)
        return std::nullopt;
    notice_owed_ = false;
    std::string_view text;
    switch (mode_) {
        case HatMode::Pad:
            text = "Normal mode";
            break;
        case HatMode::Paddle:
            text = "Paddle mode";
            break;
        case HatMode::Spinner:
            text = "Spinner mode";
            break;
    }
    InputNotice n{.kind = InputNoticeKind::DialMode, .text = {}};
    (void)n.text.assign(text);
    return n;
}

}
