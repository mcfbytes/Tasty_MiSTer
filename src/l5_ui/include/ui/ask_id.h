// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "infra/seat.h"

namespace mister::ui {

class AskId {
    TASTY_SEAT_RESIDENT(Ui);

public:
    constexpr AskId() noexcept = default;

    [[nodiscard]] constexpr AskId next() const noexcept { return AskId{n_ + 1 != 0 ? n_ + 1 : 1}; }

    constexpr explicit operator bool() const noexcept { return n_ != 0; }

    friend constexpr bool operator==(AskId, AskId) noexcept = default;

private:
    constexpr explicit AskId(std::uint32_t n) noexcept : n_(n) {}

    std::uint32_t n_ = 0;
};

}
