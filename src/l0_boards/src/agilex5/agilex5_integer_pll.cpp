// SPDX-License-Identifier: GPL-3.0-or-later
#include "boards/agilex5/agilex5_integer_pll.h"

#include <cmath>
#include <cstdint>

#include "hal/pll_block.h"
#include "hal/pll_payload.h"

namespace mister::boards::agilex5 {

namespace {

constexpr std::uint32_t kRefMhz = 50;
constexpr std::uint32_t kPfdFloorMhz = 10;
constexpr std::uint32_t kNMax = 5;
constexpr std::uint32_t kMMin = 4;
constexpr std::uint32_t kMMax = 320;
constexpr std::uint32_t kVcoMinMhz = 600;
constexpr std::uint32_t kVcoMaxMhz = 3200;

constexpr std::uint32_t kVcoRoomyMhz = 3100;
constexpr double kExactMhz = 1e-9;
constexpr std::uint32_t kCMax = 510;
constexpr double kOutMaxMhz = 148.5;

struct Counters {
    std::uint32_t n = 1;
    std::uint32_t m = 1;
    std::uint32_t c = 1;

    [[nodiscard]] double output_mhz() const noexcept {
        const double vco_n = kRefMhz * m;
        const double divide = n * c;
        return vco_n / divide;
    }

    [[nodiscard]] double vco_mhz() const noexcept {
        const double vco_n = kRefMhz * m;
        return vco_n / n;
    }

    [[nodiscard]] bool roomier_than(const Counters& other) const noexcept {
        if ((n < kNMax) != (other.n < kNMax))
            return n < kNMax;
        const bool room = vco_mhz() <= kVcoRoomyMhz;
        if (room != (other.vco_mhz() <= kVcoRoomyMhz))
            return room;
        if (vco_mhz() != other.vco_mhz())
            return room ? vco_mhz() > other.vco_mhz() : vco_mhz() < other.vco_mhz();
        return n > other.n;
    }

    [[nodiscard]] hal::PllSettings settings() const noexcept {
        return hal::PllSettings{
            .m = hal::PllPayload::divide_by(m),
            .n = hal::PllPayload::divide_by(n),
            .c = hal::PllPayload::divide_by(c),
            .k = hal::PllPayload{hal::kPllZeroFraction}
        };
    }
};

[[nodiscard]] std::optional<Counters> nearest(double target) noexcept {
    std::optional<Counters> best{};
    double best_err = 0.0;
    for (std::uint32_t n = 1; n <= kNMax; ++n) {
        if (kRefMhz < kPfdFloorMhz * n)
            continue;
        for (std::uint32_t m = kMMin; m <= kMMax; ++m) {
            const std::uint32_t vco_n = kRefMhz * m;
            if (vco_n < kVcoMinMhz * n || vco_n > kVcoMaxMhz * n)
                continue;

            const double ideal = std::floor(Counters{n, m, 1}.output_mhz() / target);
            const std::uint32_t below = ideal < 1.0
                ? 1u
                : (ideal >= kCMax ? kCMax : static_cast<std::uint32_t>(ideal));
            for (std::uint32_t c = below; c <= below + 1u && c <= kCMax; ++c) {
                const Counters k{n, m, c};
                const double err = std::fabs(k.output_mhz() - target);
                if (n == kNMax && err > kExactMhz)
                    continue;
                if (k.output_mhz() > kOutMaxMhz + kExactMhz)
                    continue;
                const bool tie = best && std::fabs(err - best_err) <= kExactMhz;
                if (!best || (!tie && err < best_err) || (tie && k.roomier_than(*best))) {
                    best = k;
                    best_err = err;
                }
            }
        }
    }
    return best;
}

}

std::optional<hal::PixelPllPlan> IntegerPll::plan(hal::PixelClockMhz target) const noexcept {
    TASTY_SEAT_BODY(IntegerPll);

    const double lowest = Counters{1, kVcoMinMhz / kRefMhz, kCMax}.output_mhz();
    if (target.mhz() < lowest || target.mhz() > kOutMaxMhz + kExactMhz)
        return std::nullopt;
    const auto k = nearest(target.mhz());
    if (!k)
        return std::nullopt;
    const auto achieved = hal::PixelClockMhz::of(k->output_mhz());
    if (!achieved)
        return std::nullopt;

    return hal::PixelPllPlan{
        .block = hal::PllBlock::of(k->settings()),
        .achieved = *achieved,
        .approximated = false
    };
}

hal::PixelClockMhz IntegerPll::held_scanrate_clock(
    const hal::ScanrateClocks& clocks
) const noexcept {
    TASTY_SEAT_BODY(IntegerPll);
    return clocks.table;
}

hal::TrimRoom IntegerPll::trim_room(hal::PixelClockMhz) const noexcept {
    TASTY_SEAT_BODY(IntegerPll);
    return hal::TrimRoom::Trims;
}

}
