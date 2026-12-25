// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "infra/serial.h"

namespace mister::app::api {

struct ClientKey {
    std::uint32_t v = 0;
    using serial_rule = infra::serial::SkipZero<std::uint32_t>;

    [[nodiscard]] constexpr ClientKey next() const noexcept { return infra::serial::next(*this); }

    friend constexpr bool operator==(ClientKey, ClientKey) = default;
};

}
