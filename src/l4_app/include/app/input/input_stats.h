// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/input/input_build.h"
#include "app/input/input_key_counts.h"
#include "app/input/input_sample.h"
#include "infra/tally.h"
#include "svc/input/input_service_counts.h"
#include "svc/types.h"

namespace mister::app::input {

struct InputStats {
    infra::Tally rounds{};
    infra::Tally rt_rounds{};
    infra::Tally events{};
    infra::Tally keys_published{};
    infra::Tally keys_emitted{};
    infra::Tally mouse_packets{};
    infra::Tally kicks{};
    infra::Tally enumerate_failures{};
    infra::Tally rt_errors{};
    infra::Tally fd_evictions{};
    infra::Tally edge_resets{};

    infra::Tally devices{};
    infra::Tally registered{};
    svc::JoyMask joy_seen{};
    svc::PlayerMask joy_players{};
    infra::Tally captures{};

    svc::input::InputServiceCounts service{};
    infra::Tally rejected{};

    InputKeyCounts keys{};
};

InputStats collect_input_stats(const InputSample& s, const InputBuild::Counts& b) noexcept;

}
