// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <span>
#include <type_traits>

#include "infra/affine.h"
#include "infra/indexed_array.h"
#include "infra/seat.h"

namespace mister::infra {

class LatHist {
    TASTY_SEAT_EXEMPT(component);

public:
    void record(std::chrono::nanoseconds d) noexcept {
        ++count_;
        if (d > max_ || count_ == 1)
            max_ = d;
    }

    std::uint64_t count() const noexcept { return count_; }

    std::chrono::nanoseconds max_ns() const noexcept { return max_; }

private:
    std::uint64_t count_ = 0;
    std::chrono::nanoseconds max_{};
};

struct LatHistBucketCount {
    std::size_t v = 0;
    using affine_count = LatHistBucketCount;
    friend constexpr auto operator<=>(LatHistBucketCount, LatHistBucketCount) = default;
};

struct LatHistBucket {
    std::size_t v = 0;
    using affine_count = LatHistBucketCount;
    using affine_index = LatHistBucket;
    friend constexpr auto operator<=>(LatHistBucket, LatHistBucket) = default;
};

struct LatHistBuckets {
    TASTY_SEAT_EXEMPT(component);
    LatHistBucketCount buckets{};
    std::chrono::nanoseconds first_edge{};

    [[nodiscard]] constexpr LatHistBucket last() const noexcept {
        return affine::end_of<LatHistBucket>(buckets) - LatHistBucketCount{1};
    }

    [[nodiscard]] constexpr LatHistBucket bucket_of(std::chrono::nanoseconds d) const noexcept {
        LatHistBucket b{};
        for (std::chrono::nanoseconds edge = first_edge; d >= edge && b < last(); edge += edge)
            b += LatHistBucketCount{1};
        return b;
    }

    [[nodiscard]] constexpr std::chrono::nanoseconds upper_edge(LatHistBucket b) const noexcept {
        std::chrono::nanoseconds edge = first_edge;
        for (LatHistBucket i{}; i < b; i += LatHistBucketCount{1})
            edge += edge;
        return edge;
    }

    template <class Count>
    [[nodiscard]] constexpr LatHistBucket bucket_reaching(
        std::span<const std::type_identity_t<Count>> hist,
        Count rank
    ) const noexcept {
        Count seen{};
        LatHistBucket b{};
        for (; b < last(); b += LatHistBucketCount{1}) {
            seen += at_index(hist, b);
            if (seen >= rank)
                break;
        }
        return b;
    }
};

}
