// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "infra/tally.h"

namespace mister::proto {

struct LateAnswers {
    infra::Tally count{};
    std::uint32_t max_us = 0;
};

}
