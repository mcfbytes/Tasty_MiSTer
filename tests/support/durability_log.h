// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <atomic>
#include <cstdint>

#include "infra/tally.h"
#include "svc/durable_write.h"

namespace mister::svc {

struct DurabilityLog {
    infra::Tally file_syncs{};
    infra::Tally dir_syncs{};
    infra::Tally renames{};
    infra::Tally dir_sync_failures{};
    std::uint64_t last_file_sync = 0;
    std::uint64_t last_rename = 0;
};

struct DurabilityCountersTestAccess {
    [[nodiscard]] static DurabilityLog log(const DurabilityCounters& c) noexcept {
        constexpr auto kOrder = std::memory_order_relaxed;
        return DurabilityLog{
            .file_syncs = infra::Tally{c.file_syncs_.load(kOrder)},
            .dir_syncs = infra::Tally{c.dir_syncs_.load(kOrder)},
            .renames = infra::Tally{c.renames_.load(kOrder)},
            .dir_sync_failures = infra::Tally{c.dir_sync_failures_.load(kOrder)},
            .last_file_sync = c.last_file_sync_.load(kOrder),
            .last_rename = c.last_rename_.load(kOrder)
        };
    }
};

}
