// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <span>

#include "infra/opt_ref.h"
#include "infra/seat.h"

namespace mister::os::connect {

template <class Row, std::size_t N>
class BluezRows {
    TASTY_SEAT_EXEMPT(component);

public:
    [[nodiscard]] infra::OptRef<Row> add() noexcept {
        if (taken_ == N)
            return {};
        Row& row = rows_[taken_++];
        row = Row{};
        return infra::OptRef<Row>{row};
    }

    [[nodiscard]] bool push(const Row& row) noexcept {
        if (taken_ == N)
            return false;
        rows_[taken_++] = row;
        return true;
    }

    [[nodiscard]] std::span<const Row> taken() const noexcept { return {rows_.data(), taken_}; }

private:
    std::array<Row, N> rows_{};
    std::size_t taken_ = 0;
};

}
