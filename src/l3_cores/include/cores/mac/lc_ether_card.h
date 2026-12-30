// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <memory>

#include "cores/mac/lc_ether_front.h"
#include "cores/mac/sonic_card.h"
#include "svc/nic_grant.h"
#include "svc/nic_personality.h"

namespace mister::cores::mac {

extern template class SonicCard<LcEtherFront>;
using LcEtherCard = SonicCard<LcEtherFront>;

[[nodiscard]] std::unique_ptr<svc::INicPersonality> make_lc_ether_card(const svc::NicGrant& grant);

}
