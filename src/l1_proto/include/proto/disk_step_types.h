// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <compare>
#include <cstdint>
#include <span>

#include "infra/affine.h"
#include "proto/disk_poll_step.h"

namespace mister::proto {

struct DiskStepCount {
    std::uint8_t v = 0;
    using affine_count = DiskStepCount;

    [[nodiscard]] static constexpr DiskStepCount of(std::span<const DiskPollStep> steps) noexcept {
        return DiskStepCount{static_cast<std::uint8_t>(steps.size())};
    }

    friend constexpr bool operator==(DiskStepCount, DiskStepCount) = default;
    friend constexpr auto operator<=>(DiskStepCount, DiskStepCount) = default;
};

struct DiskStepIndex {
    std::uint8_t v = 0;
    using affine_count = DiskStepCount;
    using affine_index = DiskStepIndex;
    [[nodiscard]] constexpr DiskStepIndex next() const noexcept;

    [[nodiscard]] constexpr DiskStepIndex prior() const noexcept;
    friend constexpr bool operator==(DiskStepIndex, DiskStepIndex) = default;
    friend constexpr auto operator<=>(DiskStepIndex, DiskStepIndex) = default;
};

static_assert(infra::affine::Index<DiskStepIndex>);

inline constexpr DiskStepIndex kHeadStep{};

constexpr DiskStepIndex DiskStepIndex::next() const noexcept {
    return *this + DiskStepCount{1};
}

constexpr DiskStepIndex DiskStepIndex::prior() const noexcept {
    return *this - DiskStepCount{1};
}

}
