// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/mac/lc_ether_card.h"

namespace mister::cores::mac {

std::unique_ptr<svc::INicPersonality> make_lc_ether_card(const svc::NicGrant& grant) {
    return std::make_unique<LcEtherCard>(grant);
}

}
