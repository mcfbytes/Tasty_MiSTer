// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "app/hd/pad_part.h"
#include "infra/enum_set.h"

namespace mister::app::hd {

class PadParts {
public:
    constexpr PadParts() noexcept = default;

    [[nodiscard]] constexpr PadParts with(PadPart p) const noexcept {
        PadParts r = *this;
        r.set_.insert(p);
        return r;
    }

    [[nodiscard]] constexpr bool contains(PadPart p) const noexcept { return set_.contains(p); }

    [[nodiscard]] constexpr bool empty() const noexcept { return set_.is_empty(); }

    friend constexpr bool operator==(PadParts, PadParts) = default;

private:
    infra::EnumSet<PadPart, std::uint32_t> set_{};
};

static_assert(sizeof(PadParts) == sizeof(std::uint32_t), "one bit per part in a word");

}
