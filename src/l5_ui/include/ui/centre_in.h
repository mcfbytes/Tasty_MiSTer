// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "ui/types.h"

namespace mister::ui {

template <class N>
struct CentreIn {
    N span{};

    [[nodiscard]] constexpr N before(N run) const noexcept {
        constexpr std::uint32_t kSides = 2;
        return run < span ? (span - run) / kSides : N{};
    }

    [[nodiscard]] constexpr N middle() const noexcept { return before(N{}); }
};

static_assert(CentreIn{RowCount{14}}.before(RowCount{5}) == RowCount{4});
static_assert(CentreIn{RowCount{14}}.before(RowCount{15}).empty());
static_assert(CentreIn{RowCount{16}}.middle() == RowCount{8});

}
