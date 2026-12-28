// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>

namespace mister::cores {

struct FactFiles {
    std::string_view image{};
    std::string_view save{};
};

}
