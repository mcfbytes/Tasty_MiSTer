// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <type_traits>

#include "infra/tally.h"

namespace mister::svc::disc {

struct DiscCounters {
    infra::Tally sync_decompress{};
    infra::Tally park_timeouts{};
    infra::Tally prefetch_refusals{};
};

static_assert(std::is_trivially_copyable_v<DiscCounters>);
static_assert(std::is_nothrow_default_constructible_v<DiscCounters>);

}
