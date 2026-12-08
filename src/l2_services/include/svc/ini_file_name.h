// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>

#include "infra/fixed_str.h"
#include "infra/prelude.h"

namespace mister::svc {

using IniFileName = FixedStr<64, StrFit::Clip>;

[[nodiscard]] constexpr IniFileName ini_file_name(std::string_view s) noexcept {
    IniFileName out;
    (void)out.assign(s);
    return out;
}

}
