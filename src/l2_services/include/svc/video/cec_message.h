// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstdint>

#include "svc/video/cec_opcode.h"
#include "svc/video/cec_route.h"
#include "svc/video/cec_types.h"

namespace mister::svc::video {

struct CecMessage {
    CecRoute route{};
    CecOpcode opcode{};
    CecLength length{};
    std::array<std::uint8_t, 14> data{};
};

}
