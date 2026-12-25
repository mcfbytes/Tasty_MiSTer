// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>
#include <optional>

#include "app/bootcore_offer.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "os/clock.h"
#include "os/deadline.h"
#include "proto/types.h"
#include "svc/types.h"

namespace mister::ui {

struct PageContext;

class BootcoreCountdown {
    TASTY_SEAT_RESIDENT(Ui);

public:
    [[nodiscard]] bool tick(PageContext& ctx);

    [[nodiscard]] bool on_key(proto::KeyCode edge) noexcept;

    [[nodiscard]] bool claims(proto::KeyCode edge) noexcept;

    void cancel() noexcept;

    void on_core_loaded(bool front_end) noexcept;

    [[nodiscard]] bool armed() const noexcept { return state_ == State::Counting; }

    [[nodiscard]] bool loading() const noexcept { return state_ == State::Loading; }

    [[nodiscard]] std::optional<std::chrono::seconds> remaining(
        os::RawMonotonicClock::time_point now
    ) const noexcept;

    [[nodiscard]] const app::BootcoreOffer& offer() const noexcept { return offer_; }

    [[nodiscard]] infra::Tally refusals() const noexcept { return refusals_; }

private:
    enum class State : std::uint8_t { Waiting, Counting, Loading, Spent };

    void load_(PageContext& ctx);

    app::BootcoreCell::Reader reader_{};
    app::BootcoreOffer offer_{};
    os::Deadline due_ = os::Deadline::immediate();
    State state_ = State::Waiting;
    bool key_first_ = false;
    std::optional<svc::EvdevCode> ending_key_{};
    infra::Tally refusals_{};
};

}
