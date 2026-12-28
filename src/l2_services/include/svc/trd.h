// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "proto/types.h"

namespace mister::svc::trd {

enum class Container : std::uint8_t { Scl, Fdi, Udi };

inline constexpr proto::FileSize kMostContainerBytes{4 * 1024 * 1024};

[[nodiscard]] std::vector<std::byte> to_trd(std::span<const std::byte> file, Container container);

}
