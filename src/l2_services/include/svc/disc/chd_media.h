// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <memory>

#include "infra/niche.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/release_gen.h"
#include "svc/disc/chd_geometry.h"
#include "svc/disc/chd_source.h"

namespace mister::svc::disc {

struct ChdMedia {
    TASTY_SEAT_MEDIATOR(Any, Any);

    static constexpr bool kResetOnReap = true;
    std::unique_ptr<IChdSource> src{};

    ChdGeometry geo{};
    HunkCount forward_span{};

    xthread::ReleaseGen stamp{};
};

}
