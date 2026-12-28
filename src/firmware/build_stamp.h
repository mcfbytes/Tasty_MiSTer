// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>

namespace mister::fw {

[[nodiscard]] std::string_view build_line() noexcept;

void print_build_line() noexcept;

}
