// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>

#include "cores/x86/dos_name83.h"

namespace mister::cores::x86 {

struct DosPattern {
    static constexpr char kAny = '?';

    Name83 places{};

    [[nodiscard]] static DosPattern of(std::string_view leaf) noexcept;
    [[nodiscard]] bool matches(const Name83& name) const noexcept;

    friend constexpr bool operator==(DosPattern, DosPattern) = default;
};

}
