// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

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

template <class Field>
consteval std::optional<Field> min_measured_timing(Field LinkTimingValues::* field) {
    std::optional<Field> least;
    for (const BoardProfile* p : board_table()) {
        if (!all_measured(p->timing))
            continue;
        const Field value = LinkTimingValues::measured(p->timing).*field;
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
