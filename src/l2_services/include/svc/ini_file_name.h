// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>

#include "infra/ascii.h"
#include "infra/fixed_str.h"
#include "infra/prelude.h"

namespace mister::svc {

using IniFileName = FixedStr<128, StrFit::Clip>;

[[nodiscard]] constexpr IniFileName ini_file_name(std::string_view s) noexcept {
    IniFileName out;
    (void)out.assign(s);
    return out;
}

[[nodiscard]] constexpr std::string_view ini_short_name(std::string_view path) noexcept {
    constexpr std::string_view kStem = "MiSTer";
    std::string_view s = path.substr(path.rfind('/') + 1);
    if (infra::istarts_with(s, kStem))
        s.remove_prefix(kStem.size());
    return s.substr(0, s.rfind('.'));
}

}
