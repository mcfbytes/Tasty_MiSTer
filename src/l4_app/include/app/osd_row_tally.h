// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "infra/seat.h"
#include "infra/tally.h"

namespace mister::app {

struct OsdRowTally {
    TASTY_SEAT_RESIDENT(RT);
    infra::Tally rows_flushed{};
    infra::Tally flush_failures{};
    infra::Tally commits_refused{};
    infra::Tally sample_refusals{};
    infra::Tally starved{};
    std::uint32_t backlog_hw = 0;

    infra::Tally page_rows_sent{};
    infra::Tally status_rows_sent{};

    infra::Tally menu_ctls_sent{};

    infra::Tally rotations_sent{};
    infra::Tally rotation_failures{};
};

}
