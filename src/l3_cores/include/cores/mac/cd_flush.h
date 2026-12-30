// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

#include "infra/endian.h"
#include "infra/serial.h"

namespace mister::cores::mac {

struct CdFlush {
    std::uint32_t v = 0;
    using serial_rule = infra::serial::ThroughZero<std::uint32_t>;

    [[nodiscard]] constexpr CdFlush next() const noexcept { return infra::serial::next(*this); }

    constexpr void store_le32(std::span<std::byte, 4> dst) const noexcept {
        infra::store_le<std::uint32_t>(dst, v);
    }

    friend constexpr bool operator==(CdFlush, CdFlush) = default;
};

}
