// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <optional>

#include "hal/board_profile.h"
#include "hal/fact_field.h"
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
    if (!p.pair_stat_offset)
        return std::nullopt;
    const auto gpo = p.gpo_offset.resolve(ERR_SITE(), fact_ordinal(FactField::GpoOffset));
    const auto gpi = p.gpi_offset.resolve(ERR_SITE(), fact_ordinal(FactField::GpiOffset));
    if (!gpo || !gpi)
        return std::nullopt;
    return PostedPair{LwOffset{*gpo}, LwOffset{*gpi}, *p.pair_stat_offset};
}

}
