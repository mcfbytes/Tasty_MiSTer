// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

namespace mister::cores {

enum class DiscRestart : std::uint8_t {
    ByFolder,
    No,
    Yes,
};

}
