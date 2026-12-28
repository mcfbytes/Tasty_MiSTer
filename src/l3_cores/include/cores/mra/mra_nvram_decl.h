// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>

#include "cores/nvram_save.h"

namespace mister::cores::mra {

inline constexpr std::uint64_t kNvramCap = 1024u * 1024u;

struct NvramDecl {

    std::optional<NvramSave> save{};
    std::size_t after = 0;
};

}
