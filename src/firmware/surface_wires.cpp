// SPDX-License-Identifier: GPL-3.0-or-later
#include "surface_wires.h"

namespace mister::fw {

SurfaceWires::SurfaceWires(hal::ISpiTransport& link) noexcept : wire_{surface_, link} {}

}
