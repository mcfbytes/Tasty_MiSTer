// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>

#include "app/bootcore_offer.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "os/clock.h"
#include "ui/page.h"

namespace mister::ui {

struct PageContext;

class BootcoreCountdown {
    TASTY_SEAT_RESIDENT(Ui);

public:
    [[nodiscard]] std::unique_ptr<Page> tick(PageContext& ctx);

    void cancel() noexcept;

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
    os::RawMonotonicClock::time_point due_{};
    State state_ = State::Waiting;
    infra::Tally refusals_{};
};

}
