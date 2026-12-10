// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/menu_lock.h"

#include <array>

#include "ui/ui_event.h"

namespace mister::ui {
namespace {

using Step = MenuLockKnobs::Step;

struct EdgeStep {
    UiEvent::Button button;
    Step step;
};

constexpr auto kEdgeSteps = std::to_array<EdgeStep>({
    {UiEvent::Up, Step::Up},
    {UiEvent::Down, Step::Down},
    {UiEvent::Left, Step::Left},
    {UiEvent::Right, Step::Right},
    {UiEvent::Select, Step::A},
    {UiEvent::Back, Step::B},
    {UiEvent::PadBack, Step::B},
});

[[nodiscard]] std::optional<Step> step_of(UiButtonMask pressed) noexcept {
    for (const EdgeStep& e : kEdgeSteps) {
        if (pressed.intersects({e.button}))
            return e.step;
    }
    return std::nullopt;
}

}

void MenuLock::set_knobs(MenuLockKnobs k, bool at_boot) noexcept {
    TASTY_SEAT_BODY(MenuLock);
    if (k != knobs_)
        matched_ = {};
    knobs_ = k;
    if (at_boot)
        locked_ = k.locked();
    if (!k.locked())
        locked_ = false;
}

bool MenuLock::locked(os::RawMonotonicClock::time_point now) noexcept {
    TASTY_SEAT_BODY(MenuLock);
    const bool lapses = knobs_.locked() && knobs_.unlocked_for != std::chrono::seconds{};
    if (!locked_ && lapses && unlocked_at_ && now - *unlocked_at_ >= knobs_.unlocked_for) {
        relock_();
    }
    return locked_;
}

void MenuLock::note_open(os::RawMonotonicClock::time_point now) noexcept {
    TASTY_SEAT_BODY(MenuLock);
    if (!locked_)
        unlocked_at_ = now;
}

bool MenuLock::feed(UiButtonMask pressed, os::RawMonotonicClock::time_point now) noexcept {
    TASTY_SEAT_BODY(MenuLock);
    if (!locked_ || !knobs_.locked())
        return false;
    const std::optional<Step> edge = step_of(pressed);
    if (!edge)
        return false;
    if (*edge != knobs_.owed(matched_))
        matched_ = {};
    if (*edge == knobs_.owed(matched_))
        matched_ += LockStepCount{1};
    if (matched_ < knobs_.count)
        return false;
    locked_ = false;
    matched_ = {};
    unlocked_at_ = now;
    return true;
}

void MenuLock::lock_now() noexcept {
    TASTY_SEAT_BODY(MenuLock);
    relock_();
}

void MenuLock::relock_() noexcept {
    TASTY_SEAT_BODY(MenuLock);
    locked_ = knobs_.locked();
    matched_ = {};
    unlocked_at_.reset();
}

}
