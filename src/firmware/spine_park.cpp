// SPDX-License-Identifier: GPL-3.0-or-later
#include "spine_park.h"

#include <utility>

#include "ground.h"

namespace mister::fw {

SpinePark SpinePark::open(Ground& g) noexcept {
    SpinePark p;
    auto diag = xthread::ParkFds::create(g.wakes.diag_wake);
    if (!diag) {
        g.verdict.refuse("T-DIAG/T-UI: ParkFds::create", diag.error());
        return p;
    }
    p.diag.emplace(std::move(*diag));
    auto ui = xthread::ParkFds::create(g.wakes.ui_wake);
    if (!ui) {
        g.verdict.refuse("T-DIAG/T-UI: ParkFds::create", ui.error());
        return p;
    }
    p.ui.emplace(std::move(*ui));
    auto main = xthread::ParkFds::create(g.wakes.main_wake, g.wakes.main_stop);
    if (!main) {
        g.verdict.refuse("MAIN: ParkFds::create", main.error());
        return p;
    }
    p.main.emplace(std::move(*main));
    return p;
}

}
