// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <optional>

#include "proto/drive_speed.h"
#include "proto/types.h"
#include "svc/msf.h"

namespace mister::cores::minimig {

struct SectorRate {
    proto::BlockCount per_second{svc::kFramesPerSecond};

    static const SectorRate kSingle;
    static const SectorRate kDouble;

    [[nodiscard]] constexpr std::optional<SectorRate> at(proto::DriveSpeed speed) const noexcept {
        const std::optional<proto::RateMultiple> times = proto::RateMultiple::of(speed);
        if (!times)
            return std::nullopt;
        return SectorRate{times->blocks(per_second)};
    }

    [[nodiscard]] constexpr std::chrono::milliseconds time_of(proto::BlockCount n) const noexcept {
        constexpr std::chrono::milliseconds kSecond{std::chrono::seconds{1}};
        constexpr proto::BlockCount kOne{1};
        return kSecond * (n / kOne) / (per_second / kOne);
    }

    friend constexpr bool operator==(SectorRate, SectorRate) = default;
};

inline constexpr SectorRate SectorRate::kSingle{proto::BlockCount{svc::kFramesPerSecond}};
inline constexpr SectorRate SectorRate::kDouble{proto::BlockCount{2 * svc::kFramesPerSecond}};

}
