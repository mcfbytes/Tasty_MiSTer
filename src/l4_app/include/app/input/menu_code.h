// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "svc/types.h"

namespace mister::app::input {

inline constexpr svc::EvdevCode kKeyF12{88};
inline constexpr svc::EvdevCode kKeyMenu{139};
inline constexpr svc::EvdevCode kKeyHomepage{172};

[[nodiscard]] constexpr svc::EvdevCode typed_code(svc::EvdevCode code) noexcept {
    return code == kKeyHomepage ? kKeyMenu : code;
}

[[nodiscard]] constexpr svc::EvdevCode menu_code(svc::EvdevCode code) noexcept {
    return typed_code(code) == kKeyMenu ? kKeyF12 : code;
}

}
