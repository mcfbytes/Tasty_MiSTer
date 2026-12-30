// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "cores/n64/n64_memory_type.h"
#include "cores/n64/n64_save_layout_key.h"
#include "cores/save_row_count.h"

namespace mister::cores::n64 {

struct SaveLayoutBits {
    MemoryType cart = MemoryType::None;
    bool tpak = false;
    bool tpak_port = false;

    [[nodiscard]] constexpr SaveLayoutKey with_rows(SaveRowCount rows) const noexcept {
        return SaveLayoutKey{cart, tpak, rows, tpak_port};
    }
};

}
