// SPDX-License-Identifier: GPL-3.0-or-later
#include "hal/boards_table.h"

#include <expected>
#include <string_view>

#include "infra/error.h"
#include "infra/prelude.h"

namespace mister::hal {

[[nodiscard]] Ex<const BoardProfile*> select_board(const CompatibleBlob& blob) {
    for (const BoardProfile* p : kBoardTable) {
        for (const std::string_view s : p->compatible) {
            if (blob.contains(s))
                return p;
        }
    }
    return std::unexpected(Error{Errc::dt_missing, ERR_SITE(), 0});
}

}
