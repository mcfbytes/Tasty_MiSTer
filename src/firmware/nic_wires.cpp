// SPDX-License-Identifier: GPL-3.0-or-later
#include "nic_wires.h"

namespace mister::fw {

NicWires::NicWires(Ground& ground) noexcept : inbox_{ground.wakes.nic_wake} {}

}
