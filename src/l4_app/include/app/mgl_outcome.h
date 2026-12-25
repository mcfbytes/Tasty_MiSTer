// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>

#include "app/mgl_ticket.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"

namespace mister::app {

enum class MglVerdict : std::uint8_t { Pending, Played, Failed };

struct MglOutcome {
    MglVerdict verdict = MglVerdict::Pending;
    Errc why{};
};

class MglOutcomes {
    TASTY_SEAT_EXEMPT(component);

public:
    void take() noexcept { newest_ = newest_.next(); }

    [[nodiscard]] MglTicket newest() const noexcept { return newest_; }

    void withdraw() noexcept { newest_ = newest_.next(); }

    void begin() noexcept {
        settle(Errc::cancelled);
        running_ = newest_;
    }

    [[nodiscard]] bool unsettled() const noexcept { return !(running_ == settled_); }

    void settle(std::optional<Errc> why) noexcept {
        if (!unsettled())
            return;
        settled_ = running_;
        why_ = why;
    }

    [[nodiscard]] MglOutcome of(MglTicket ticket) const noexcept {
        if (ticket == settled_) {
            if (why_)
                return {.verdict = MglVerdict::Failed, .why = *why_};
            return {.verdict = MglVerdict::Played};
        }
        if (ticket == newest_ || ticket == running_)
            return {};
        return {.verdict = MglVerdict::Failed, .why = Errc::cancelled};
    }

private:
    MglTicket newest_{};
    MglTicket running_{};
    MglTicket settled_{};
    std::optional<Errc> why_{};
};

}
