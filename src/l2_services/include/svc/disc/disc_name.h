// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>

namespace mister::svc::disc {

[[nodiscard]] bool one_game_by_name(std::string_view a, std::string_view b) noexcept;

}
