// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <span>
#include <string>
#include <string_view>

#include "infra/prelude.h"
#include "infra/seat.h"
#include "svc/disc/disc_identity.h"

namespace mister::cores {

struct DiscGames {
    TASTY_SEAT_EXEMPT(component);

    svc::disc::DiscIdText started{};
    svc::disc::DiscIdText mounted{};

    void core_reset() noexcept {
        if (started != mounted)
            started = {};
    }
};

struct LadderCarry {
    std::string_view last_dir{};
    bool noreset = false;
    std::span<const std::string> slot_paths{};
    DiscGames games{};
    bool drive_sounds = false;
};

}
