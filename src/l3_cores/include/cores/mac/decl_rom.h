// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <span>

namespace mister::cores::mac {

[[nodiscard]] bool is_declaration_rom(std::span<const std::byte> image) noexcept;

}
