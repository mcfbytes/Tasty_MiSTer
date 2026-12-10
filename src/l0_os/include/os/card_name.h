// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <string_view>

#include "infra/error.h"
#include "infra/fixed_str.h"
#include "infra/prelude.h"
#include "infra/seat.h"

namespace mister::os {

class CardName {
    TASTY_SEAT_EXEMPT(component);

public:
    static constexpr std::size_t kMaxBytes = 8;

    [[nodiscard]] static Ex<CardName> parse(std::string_view text) noexcept;

    [[nodiscard]] std::string_view view() const noexcept { return text_.view(); }

    friend bool operator==(const CardName&, const CardName&) = default;

private:
    FixedStr<kMaxBytes + 2, StrFit::Clip> text_{};
};

}
