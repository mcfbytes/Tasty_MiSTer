// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <chrono>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "infra/indexed_array.h"
#include "infra/lat_hist.h"
#include "infra/narrow_duration.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/telemetry.h"
#include "svc/types.h"

namespace mister::svc {

inline constexpr std::size_t kIoPassBuckets = 20;
inline constexpr std::chrono::nanoseconds kIoPassFirstBucketEdge{1024};
inline constexpr infra::LatHistBuckets kIoPassGeometry{
    infra::LatHistBucketCount{kIoPassBuckets},
    kIoPassFirstBucketEdge
};

inline constexpr std::uint32_t kIoPassPercentileDenominator = 100;

using IoPassMicros = infra::Micros32;

struct IoPassCount {
    std::uint32_t v = 0;
    using affine_count = IoPassCount;

    [[nodiscard]] constexpr bool is_multiple_of(IoPassCount every) const noexcept {
        return v % every.v == 0;
    }

    [[nodiscard]] constexpr IoPassCount p99_rank() const noexcept {
        return IoPassCount{v - v / kIoPassPercentileDenominator};
    }

    friend constexpr bool operator==(IoPassCount, IoPassCount) = default;
    friend constexpr auto operator<=>(IoPassCount, IoPassCount) = default;
};

static_assert(infra::affine::Count<IoPassCount>, "a pass count is a count");

inline constexpr IoPassCount kIoPassPublishEvery{256};

struct IoPass {
    IoPassCount passes{};
    std::chrono::nanoseconds max_ns{};
    std::array<IoPassCount, kIoPassBuckets> hist{};
    IoPassCount bulk_deferred{};
    IoPassCount bulk_run_max{};

    [[nodiscard]] constexpr IoPass with_pass(std::chrono::nanoseconds took) const noexcept {
        IoPass next = *this;
        next.passes += IoPassCount{1};
        infra::at_index(next.hist, kIoPassGeometry.bucket_of(took)) += IoPassCount{1};
        next.max_ns = std::max(max_ns, took);
        return next;
    }

    [[nodiscard]] constexpr IoPassMicros max_micros() const noexcept {
        return std::chrono::floor<IoPassMicros>(max_ns);
    }

    [[nodiscard]] constexpr IoPassMicros p99() const noexcept {
        if (passes == IoPassCount{})
            return IoPassMicros{};
        const IoPassCount want = passes.p99_rank();
        return std::chrono::ceil<IoPassMicros>(
            kIoPassGeometry.upper_edge(kIoPassGeometry.bucket_reaching(hist, want))
        );
    }
};

static_assert(std::is_trivially_copyable_v<IoPass>);
static_assert(std::is_nothrow_default_constructible_v<IoPass>);

using IoPassCell = xthread::Telemetry<IoPass, SeatTag::Io>;

}
