// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace mister::svc::xml {

[[nodiscard]] constexpr bool is_space(char c) noexcept {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

}
