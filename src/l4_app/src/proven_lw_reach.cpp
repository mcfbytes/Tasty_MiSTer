// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/proven_lw_reach.h"

#include <utility>

namespace mister::app {

Ex<hal::LwSysWindow> ProvenLwReach::discover(const proto::AxiLwDecl& decl) {
    TASTY_SEAT_BODY(ProvenLwReach);
    auto hold = lender_.hold();
    if (!hold)
        return std::unexpected(hold.error());
    if (auto e = outside_reach(hold->mapped(), decl); e)
        return std::unexpected(*e);
    return hal::LwSysWindow::discover_held(std::move(*hold), decl.offset, decl.size);
}

}
