// SPDX-License-Identifier: GPL-3.0-or-later
#include "zone_follow.h"

#include "os/local_time.h"

namespace mister::fw {

bool ZoneFollow::serve() noexcept {
    TASTY_SEAT_BODY(ZoneFollow);
    if (!kick_.outstanding())
        return false;
    kick_.consume();
    os::reload_zone();
    return true;
}

}
