// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <span>
#include <string_view>

#include "infra/error.h"
#include "infra/prelude.h"

namespace mister::os {

[[nodiscard]] Ex<std::span<char>> read_small_file(const char* path, std::span<char> buf) noexcept;

[[nodiscard]] Ex<void> write_small_file(const char* path, std::string_view text) noexcept;

}
