// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "app/hd/pad_part.h"
#include "infra/message_sum.h"

namespace mister::app::hd {

struct PadParts {
    std::uint32_t v = 0;
    [[nodiscard]] constexpr PadParts with(PadPart p) const noexcept;
    [[nodiscard]] constexpr bool contains(PadPart p) const noexcept;

    [[nodiscard]] constexpr bool empty() const noexcept { return v == 0; }

    friend constexpr bool operator==(PadParts, PadParts) = default;
};

constexpr PadParts PadParts::with(PadPart p) const noexcept {
    return PadParts{v | (std::uint32_t{1} << infra::ordinal(p))};
}

constexpr bool PadParts::contains(PadPart p) const noexcept {
    return (v & (std::uint32_t{1} << infra::ordinal(p))) != 0;
}

}
