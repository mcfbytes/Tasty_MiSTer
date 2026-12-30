// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <memory>

#include "cores/mac/quadra_ether_front.h"
#include "cores/mac/sonic_card.h"
#include "svc/nic_grant.h"
#include "svc/nic_personality.h"

namespace mister::cores::mac {

extern template class SonicCard<QuadraEtherFront>;
using QuadraEtherCard = SonicCard<QuadraEtherFront>;

[[nodiscard]] std::unique_ptr<svc::INicPersonality> make_quadra_ether_card(
    const svc::NicGrant& grant
);

}
