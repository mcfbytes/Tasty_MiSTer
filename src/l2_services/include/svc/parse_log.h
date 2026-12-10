// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "svc/config.h"
#include "svc/parse_error.h"

namespace mister::svc {

struct ParseLog {
    std::uint8_t count = 0;
    ParseError errors[kMaxParseErrors]{};

    [[nodiscard]] bool empty() const noexcept { return count == 0; }
};

}
