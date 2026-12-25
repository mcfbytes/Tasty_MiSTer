// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <compare>
#include <cstdint>

#include "infra/decimal_text.h"
#include "infra/tally.h"

namespace mister::app::api {

struct NoticeSeq {
    std::uint32_t v = 0;

    [[nodiscard]] constexpr NoticeSeq next() const noexcept { return NoticeSeq{v + 1u}; }

    [[nodiscard]] constexpr NoticeSeq past(infra::Tally lost) const noexcept {
        return NoticeSeq{v + lost.v};
    }

    [[nodiscard]] constexpr infra::Tally missed_since(NoticeSeq earlier) const noexcept {
        return infra::Tally{v - earlier.v - 1u};
    }

    [[nodiscard]] infra::DecimalText text() const noexcept { return infra::DecimalText{v}; }

    friend constexpr auto operator<=>(NoticeSeq, NoticeSeq) = default;
};

}
