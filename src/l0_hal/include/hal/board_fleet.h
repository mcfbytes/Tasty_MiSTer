// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>

#include "hal/board_profile.h"
#include "hal/boards_table.h"
#include "hal/link_timing.h"
#include "hal/program_geometry.h"

namespace mister::hal {

template <class Pred>
consteval bool every_measured_timing(Pred pred) {
    return every_measured(&BoardProfile::timing, [&](const LinkTiming& t) consteval {
        return pred(LinkTimingValues::measured(t));
    });
}

consteval std::optional<std::uint32_t> min_measured_round_budget_words() {
    std::optional<std::uint32_t> least;
    for (const BoardProfile* p : board_table()) {
        if (!all_measured(p->timing))
            continue;
        const std::uint32_t value = LinkTimingValues::measured(p->timing).round_budget_words;
        if (!least || value < *least)
            least = value;
    }
    return least;
}

consteval std::optional<std::uint32_t> min_measured_load_budget_words() {
    std::optional<std::uint32_t> least;
    for (const BoardProfile* p : board_table()) {
        if (!all_measured(p->timing))
            continue;
        const std::uint32_t value = LinkTimingValues::measured(p->timing).load_budget_words;
        if (!least || value < *least)
            least = value;
    }
    return least;
}

template <class Pred>
consteval bool every_measured_program_geometry(Pred pred) {
    return every_board([&](const BoardProfile& b) consteval {
        const auto g = b.program.geometry();
        return !g || !all_measured(*g) || pred(*g);
    });
}

}
