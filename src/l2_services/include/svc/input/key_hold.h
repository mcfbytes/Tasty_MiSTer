// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/seat.h"
#include "svc/input/held_keys.h"
#include "svc/types.h"

namespace mister::svc::input {

class KeyHold {
    TASTY_SEAT_EXEMPT(component);

public:
    constexpr void press(EvdevCode code) noexcept { down_ = down_.with_or_unchanged(code); }

    constexpr void release(EvdevCode code) noexcept {
        down_ = down_.without_or_unchanged(code);
        claimed_ = claimed_.without_or_unchanged(code);
        withheld_ = withheld_.without_or_unchanged(code);
    }

    [[nodiscard]] constexpr const HeldKeys& down() const noexcept { return down_; }

    [[nodiscard]] constexpr HeldKeys for_core() const noexcept { return down_.without(withheld_); }

    constexpr void claim(EvdevCode code) noexcept {
        if (down_.contains(code))
            claimed_ = claimed_.with(code);
    }

    constexpr void claim(const HeldKeys& codes) noexcept {
        claimed_ = claimed_.with(down_.only(codes));
    }

    constexpr void claim_all() noexcept { claimed_ = down_; }

    [[nodiscard]] constexpr bool withhold_claimed() noexcept {
        const HeldKeys before = withheld_;
        withheld_ = withheld_.with(claimed_);
        claimed_ = HeldKeys{};
        return !(withheld_ == before);
    }

    [[nodiscard]] constexpr KeyHold without(const HeldKeys& drop) const noexcept {
        KeyHold out{};
        out.down_ = down_.without(drop);
        out.claimed_ = claimed_.without(drop);
        out.withheld_ = withheld_.without(drop);
        return out;
    }

private:
    HeldKeys down_{};
    HeldKeys claimed_{};
    HeldKeys withheld_{};
};

static_assert(
    [] {
        constexpr EvdevCode ok{0x131};
        constexpr EvdevCode right{0x321};
        KeyHold h;
        h.press(ok);
        h.claim(ok);
        h.claim(right);
        h.press(right);
        if (!h.for_core().contains(ok))
            return false;
        if (!h.withhold_claimed() || h.withhold_claimed())
            return false;
        if (h.for_core() != HeldKeys{}.with(right))
            return false;
        if (!h.down().contains(ok))
            return false;
        h.press(ok);
        if (h.for_core().contains(ok))
            return false;
        h.release(ok);
        h.press(ok);
        return h.for_core() == HeldKeys{}.with(right).with(ok);
    }(),
    "KeyHold: a withheld press ends at its release, and only there"
);

}
