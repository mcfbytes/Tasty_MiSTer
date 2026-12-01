// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/board_lw_reach.h"

namespace mister::app {

Ex<hal::LwSysWindow> BoardLwReach::discover(const proto::AxiLwDecl& decl) {
    TASTY_SEAT_BODY(BoardLwReach);
    const auto& image = terms_.lw_image;
    const os::MapLength reach{image.empty() ? terms_.lw_window.len : image.size_bytes()};
    if (auto e = outside_reach(reach, decl); e)
        return std::unexpected(*e);
    if (image.empty())
        return hal::LwSysWindow::discover(terms_.lw_window, decl.offset, decl.size);
    return hal::LwSysWindow::discover_in(image, decl.offset, decl.size);
}

}
