// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>
#include <type_traits>

#include "app/core_scope.h"
#include "app/path_text.h"
#include "app/types.h"
#include "infra/fixed_str.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/telemetry.h"
#include "proto/types.h"

namespace mister::app {

struct LoadChoiceAsk {
    TASTY_SEAT_EXEMPT(const_shared);
    static constexpr std::size_t kMaxChoices = 16;
    static constexpr std::size_t kLabelMax = 24;

    CorrelationTag asked{};
    proto::IoIndex index{};
    proto::ItemOrdinal item{};
    CoreScope scope{};
    PathText path{};
    using Label = FixedStr<kLabelMax, StrFit::Clip>;

    FixedStr<32, StrFit::Clip> title{};
    std::array<Label, kMaxChoices> labels{};

    [[nodiscard]] std::span<const Label> offered() const noexcept {
        const auto unset = [](const Label& l) noexcept {
            return l.empty();
        };
        return {labels.begin(), std::ranges::find_if(labels, unset)};
    }
};

static_assert(std::is_trivially_copyable_v<LoadChoiceAsk>);

using LoadChoiceCell = xthread::Telemetry<LoadChoiceAsk, SeatTag::Main>;

}
