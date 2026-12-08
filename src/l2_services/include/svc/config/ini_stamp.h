// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <span>

#include "infra/byte_count.h"
#include "svc/types.h"

namespace mister::svc {

struct IniStamp {
    infra::ByteCount size{};
    Crc32 crc{};

    [[nodiscard]] static IniStamp of(std::span<const std::byte> bytes) noexcept;
    friend constexpr bool operator==(const IniStamp&, const IniStamp&) = default;
};

}
