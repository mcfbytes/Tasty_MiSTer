// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "svc/config/setting_number.h"

namespace mister::svc {

enum class MenuConfirm : std::uint8_t { East = 0, South = 1 };

[[nodiscard]] constexpr MenuConfirm menu_confirm_of(SettingNumber n) noexcept {
    return n == SettingNumber::of_enum(MenuConfirm::East) ? MenuConfirm::East : MenuConfirm::South;
}

}
