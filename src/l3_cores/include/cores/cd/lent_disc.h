// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/seat.h"
#include "svc/disc/disc_geometry.h"
#include "svc/disc/disc_read_service.h"

namespace mister::cores::cd {

struct LentDisc {
    TASTY_SEAT_RESIDENT(RT);

    const svc::disc::DiscGeometry& geom;
    svc::disc::DiscReadService& reads;
};

}
