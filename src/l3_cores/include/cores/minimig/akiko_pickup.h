// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <optional>

#include "cores/minimig/cd_pace.h"
#include "infra/seat.h"
#include "proto/drive_speed.h"
#include "proto/types.h"

namespace mister::cores::minimig::akiko {

class AkikoPickup {
    TASTY_SEAT_RESIDENT(Io);

public:
    using Time = std::chrono::milliseconds;

    constexpr void turn_at(SectorRate rate) noexcept { rate_ = rate; }

    constexpr void read(proto::Lba lba) noexcept { head_ = last_read_ = lba; }

    constexpr void play(proto::Lba lba) noexcept { head_ = lba; }

    constexpr void lose() noexcept { head_.reset(); }

    [[nodiscard]] constexpr Time seek_time(proto::Lba lba, proto::DriveSpeed speed) const noexcept {
        const proto::BlockCount way = distance(head_, lba);
        const bool here = way <= kNoSeek;
        if (speed == proto::DriveSpeed::Original)
            return here ? rate_.time_of(proto::BlockCount{1}) : drive_time(way);
        const Time shortest = here ? Time{} : kFastestSeek.time(drive_time(way));
        const std::optional<SectorRate> paced = rate_.at(speed);
        if (!paced)
            return shortest;
        return std::max(shortest, paced->time_of(settle(distance(last_read_, lba))));
    }

private:
    struct Step {
        proto::BlockCount way;
        proto::BlockCount time;
    };

    static constexpr std::array<Step, 5> kSteps{
        {{{0}, {19}}, {{1000}, {26}}, {{10000}, {44}}, {{100000}, {77}}, {{200000}, {102}}}
    };

    static constexpr proto::BlockCount kNoSeek{2};

    static constexpr proto::RateMultiple kFastestSeek{16};

    [[nodiscard]] static constexpr proto::BlockCount distance(
        std::optional<proto::Lba> from,
        proto::Lba to
    ) noexcept {
        if (!from)
            return (to - proto::Lba{}) + proto::BlockCount{1};
        return *from < to ? to - *from : *from - to;
    }

    [[nodiscard]] static constexpr Time drive_time(proto::BlockCount way) noexcept {
        constexpr proto::BlockCount kUnit{1};
        for (std::size_t i = 1; i < kSteps.size(); ++i) {
            const Step& near = kSteps[i - 1];
            const Step& far = kSteps[i];
            if (way > far.way)
                continue;
            const proto::BlockCount more = kUnit
                * ((far.time - near.time)
                   / kUnit
                   * ((way - near.way) / kUnit)
                   / ((far.way - near.way) / kUnit));
            return SectorRate::kSingle.time_of(near.time + more);
        }
        return SectorRate::kSingle.time_of(kSteps.back().time);
    }

    [[nodiscard]] static constexpr proto::BlockCount settle(proto::BlockCount way) noexcept {
        constexpr proto::BlockCount kNear{100};
        constexpr proto::BlockCount kThousand{1000};
        constexpr proto::BlockCount kLeast{10};
        if (way < kNear)
            return proto::BlockCount{1};
        return std::min(proto::BlockCount{1} * (way / kThousand) + kLeast, kNear);
    }

    std::optional<proto::Lba> head_{};
    std::optional<proto::Lba> last_read_{};
    SectorRate rate_ = SectorRate::kSingle;
};

}
