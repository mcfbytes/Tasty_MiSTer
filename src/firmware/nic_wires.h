// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "ground.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "svc/nic_card_setup.h"
#include "svc/nic_control.h"
#include "svc/nic_status.h"

namespace mister::fw {

struct NicWires {
    TASTY_SEAT_EXEMPT(boot);

    explicit NicWires(Ground& ground) noexcept;
    NicWires(const NicWires&) = delete;
    NicWires& operator=(const NicWires&) = delete;

    svc::NicControlInbox inbox_;
    svc::NicStatusCell status_{};
    svc::NicCardSetupCell setup_{};
};

}
