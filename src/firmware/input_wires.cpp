// SPDX-License-Identifier: GPL-3.0-or-later
#include "input_wires.h"

namespace mister::fw {

InputWires::InputWires(const BootParts& plat) noexcept : rt_input_kick_(plat.rt_wake.kicker()) {}

}
