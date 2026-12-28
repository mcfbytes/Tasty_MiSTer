// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <optional>
#include <span>

#include "svc/woz525_codec.h"

namespace mister::svc {

[[nodiscard]] std::optional<Woz525Codec::SectorOrder> order_shown_by(
    std::span<const std::byte> disk
) noexcept;

}
