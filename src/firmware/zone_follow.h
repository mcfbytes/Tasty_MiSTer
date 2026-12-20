// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/prelude.h"
#include "infra/seat.h"
#include "zone_watch.h"

namespace mister::fw {

class ZoneFollow {
    TASTY_SEAT_RESIDENT(Main);

public:
    explicit ZoneFollow(ZoneKick& kick) noexcept : kick_(kick) {}

    ZoneFollow(const ZoneFollow&) = delete;
    ZoneFollow& operator=(const ZoneFollow&) = delete;

    [[nodiscard]] bool serve() noexcept;

private:
    ZoneKick& kick_;
};

}
