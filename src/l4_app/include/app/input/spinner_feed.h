// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "app/input/pad_egress.h"
#include "infra/indexed_array.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "proto/paddle_pos.h"
#include "proto/spinner_travel.h"
#include "svc/input/pointer_rules.h"
#include "svc/input_gates.h"
#include "svc/types.h"

namespace mister::svc::input {
class InputDevice;
}

namespace mister::app::input {

class SpinnerFeed {
    TASTY_SEAT_RESIDENT(Input);

public:
    explicit SpinnerFeed(PadEgress& pads) noexcept : pads_(pads) {}

    SpinnerFeed(const SpinnerFeed&) = delete;
    SpinnerFeed& operator=(const SpinnerFeed&) = delete;

    void set_rules(svc::input::PointerRules rules) noexcept { rules_ = rules; }

    void on_report(
        const svc::input::InputDevice& d,
        std::optional<svc::PlayerIndex> player
    ) noexcept;

    void publish(bool muted, svc::InputGates gates) noexcept;

    [[nodiscard]] proto::SpinnerTravel owed(svc::PlayerIndex p) const noexcept {
        return players_[p].owed;
    }

    [[nodiscard]] proto::PaddlePos level(svc::PlayerIndex p) const noexcept {
        return players_[p].level;
    }

    [[nodiscard]] infra::Tally unrouted() const noexcept { return unrouted_; }

private:
    struct PlayerSpin {
        svc::input::SpinnerRest rest{};
        proto::SpinnerTravel owed{};
        proto::PaddlePos level{};
    };

    PadEgress& pads_;
    svc::input::PointerRules rules_{};
    infra::IndexedArray<PlayerSpin, svc::kMaxPlayers, svc::PlayerIndex> players_{};
    infra::Tally unrouted_{};
};

}
