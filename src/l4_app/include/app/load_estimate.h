// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <limits>

#include "proto/types.h"

namespace mister::app {

struct LoadEstimate {
    using Millis = std::chrono::duration<std::uint32_t, std::milli>;

    enum class Band : std::uint8_t { Short, Middle, Long };
    static constexpr std::chrono::milliseconds kShortBelow{300};
    static constexpr std::chrono::milliseconds kLongFrom{1000};

    static constexpr std::chrono::microseconds kBitstreamPerMiB{70'000};
    static constexpr std::chrono::microseconds kFileStreamPerMiB{1'400'000};
    static constexpr std::chrono::microseconds kRomSetPerMiB{160'000};
    static constexpr proto::FileSize kMiB{std::uint64_t{1} << 20};

    Millis eta{};

    [[nodiscard]] static constexpr LoadEstimate of(
        proto::FileSize bytes,
        std::chrono::microseconds per_mib
    ) noexcept {
        using Wide = std::chrono::duration<std::uint64_t, std::micro>;
        const Wide took = Wide{per_mib}
            * bytes.file_word<std::uint64_t>()
            / kMiB.file_word<std::uint64_t>();
        const auto
            ms = std::chrono::duration_cast<std::chrono::duration<std::uint64_t, std::milli>>(took);
        constexpr std::uint64_t kCap = std::numeric_limits<std::uint32_t>::max();
        return LoadEstimate{Millis{std::min(ms.count(), kCap)}};
    }

    [[nodiscard]] constexpr LoadEstimate plus(LoadEstimate other) const noexcept {
        using Wide = std::chrono::duration<std::uint64_t, std::milli>;
        constexpr std::uint64_t kCap = std::numeric_limits<std::uint32_t>::max();
        const Wide sum = Wide{eta} + Wide{other.eta};
        return LoadEstimate{Millis{std::min(sum.count(), kCap)}};
    }

    [[nodiscard]] constexpr Band band() const noexcept {
        if (eta < kShortBelow)
            return Band::Short;
        if (eta >= kLongFrom)
            return Band::Long;
        return Band::Middle;
    }

    friend constexpr bool operator==(LoadEstimate, LoadEstimate) = default;
};

static_assert(sizeof(LoadEstimate) == 4, "rides a 4-byte Event store");

}
