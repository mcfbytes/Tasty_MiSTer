// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <optional>
#include <variant>

#include "hal/board_profile.h"
#include "hal/types.h"
#include "infra/error.h"

namespace mister::hal {

struct PostedPair {
    LwOffset gpo;
    LwOffset gpi;
    LwOffset stat;

    [[nodiscard]] constexpr LwExtent reach() const noexcept {
        return std::max({gpo, gpi, stat}).plus(LwOffset{LwOffset::kDword}).lead();
    }
};

[[nodiscard]] constexpr std::optional<PostedPair> posted_pair(const BoardProfile& p) noexcept {
    const auto* lw = std::get_if<PairInLw>(&p.pair);
    if (lw == nullptr)
        return std::nullopt;
    return PostedPair{lw->gpo, lw->gpi, lw->stat};
}

}
