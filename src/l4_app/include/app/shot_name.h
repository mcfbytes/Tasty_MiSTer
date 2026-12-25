// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cstddef>
#include <string_view>

#include "infra/fixed_str.h"

namespace mister::app {

inline constexpr std::size_t kShotNameMax = 256;
using ShotName = infra::FixedStr<kShotNameMax, infra::StrFit::Reject>;

[[nodiscard]] constexpr bool is_bare_file_name(std::string_view name) noexcept {
    constexpr unsigned char kFirstPrintable = ' ';
    return !name.empty() && name.front() != '.' && std::ranges::none_of(name, [](char c) {
        return c == '/' || static_cast<unsigned char>(c) < kFirstPrintable;
    });
}

}
