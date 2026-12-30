// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/recent_row.h"

#include <cstdint>
#include <string>

#include "infra/fnv1a_32.h"
#include "ui/game_title.h"

namespace mister::ui {

std::string recent_row_title(const app::recents::RecentGames::Record& record) {

    return record.title.empty() ? game_title(record.path) : record.title;
}

RowKey recent_row_key(const app::recents::RecentGames::Record& record) noexcept {
    const std::uint32_t h = infra::fnv1a_32(record.path, infra::fnv1a_32(record.core));
    return RowKey::hashed(RowKeySpace::Recent, RowDigest{h});
}

}
