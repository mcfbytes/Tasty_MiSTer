// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>
#include <optional>

#include "cores/servant_settled.h"
#include "infra/percent.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "os/clock.h"
#include "os/deadline.h"

namespace mister::app {

enum class InfoId : std::uint8_t;
struct OwnerIo;

class ServantSaveHold final {
    TASTY_SEAT_RESIDENT(Main);

public:
    static constexpr std::chrono::seconds kNoProgressBound{10};

    static constexpr std::chrono::seconds kErrorShown{3};

    static constexpr std::chrono::seconds kSayAgain{3};

    ServantSaveHold(const os::IClock& clock, const cores::ServantSettledCell& servant) noexcept
        : clock_(clock),
          servant_(servant) {}

    ServantSaveHold(const ServantSaveHold&) = delete;
    ServantSaveHold& operator=(const ServantSaveHold&) = delete;

    void look() noexcept;

    [[nodiscard]] bool waits(OwnerIo& io) noexcept;

    [[nodiscard]] bool would_wait() const noexcept;

    void forget() noexcept;

private:
    struct Waiting {
        infra::Percent at{};
        os::Deadline stalled;
        os::Deadline say_again;
        std::optional<os::Deadline> gave_up{};
        infra::Tally failed{};
        std::optional<os::Deadline> failing{};
        bool said_failed = false;
    };

    [[nodiscard]] bool take_() noexcept;
    void say_(OwnerIo& io, InfoId id) const noexcept;

    [[nodiscard]] bool failure_stands_(infra::Tally failed) const noexcept;

    const os::IClock& clock_;
    const cores::ServantSettledCell& servant_;
    std::optional<Waiting> waiting_{};

    std::optional<cores::ServantSettled> seen_{};
};

}
