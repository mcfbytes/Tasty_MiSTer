// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>
#include <ratio>

namespace mister::svc::video {

using FabricTicks = std::chrono::duration<std::uint32_t, std::ratio<1, 100'000'000>>;

}
