// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <type_traits>

#include "infra/tally.h"

namespace mister::proto::link {

struct CaptureTally {

    static constexpr infra::Tally kMostLost{3};

    infra::Tally whole{};
    infra::Tally lost{};
    infra::Tally stray{};

    [[nodiscard]] constexpr bool given_up() const noexcept { return lost.reached(kMostLost); }
};

static_assert(std::is_trivially_copyable_v<CaptureTally>);

}
