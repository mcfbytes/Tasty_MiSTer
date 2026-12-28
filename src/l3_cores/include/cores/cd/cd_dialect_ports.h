// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "cores/cd/cd_link.h"
#include "cores/cd/lent_disc.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"

namespace mister::hal {
class DiskLamp;
}

namespace mister::cores::cd {

struct CdDialectPorts {
    TASTY_SEAT_RESIDENT(RT);

    LentDisc disc;
    ICdLink& link;
    infra::OptRef<hal::DiskLamp> lamp{};

    [[nodiscard]] bool egress_busy() const noexcept {
        return link.egress_bound() && !link.egress_idle();
    }
};

}
