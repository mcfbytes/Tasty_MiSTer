// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <compare>
#include <cstdint>
#include <string_view>

#include "infra/affine.h"
#include "infra/decimal_text.h"
#include "infra/error.h"
#include "infra/hex_text.h"
#include "infra/percent.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "os/types.h"

namespace mister::os {

using ::mister::infra::affine::operator+;
using ::mister::infra::affine::operator-;

struct ByteSize {
    TASTY_SEAT_EXEMPT(component);
    std::uint64_t v = 0;

    [[nodiscard]] static constexpr ByteSize of_bytes(std::uint64_t bytes) noexcept {
        return ByteSize{bytes};
    }

    [[nodiscard]] constexpr ByteSize times(std::uint64_t count) const noexcept {
        return ByteSize{v * count};
    }

    [[nodiscard]] constexpr std::uint64_t bytes() const noexcept { return v; }

    friend constexpr auto operator<=>(ByteSize, ByteSize) = default;
};

constexpr FileSize FileSize::of(ByteSize size) noexcept {
    return FileSize{size.bytes()};
}

struct Uptime {
    TASTY_SEAT_EXEMPT(component);
    std::chrono::seconds v{};

    [[nodiscard]] static constexpr Uptime of(std::chrono::seconds since_boot) noexcept {
        return Uptime{since_boot};
    }

    [[nodiscard]] constexpr std::chrono::seconds since_boot() const noexcept { return v; }

    friend constexpr auto operator<=>(Uptime, Uptime) = default;
};

struct CpuKhz {
    TASTY_SEAT_EXEMPT(component);
    std::uint32_t v = 0;

    [[nodiscard]] static constexpr CpuKhz of(std::uint32_t khz) noexcept { return CpuKhz{khz}; }

    [[nodiscard]] infra::DecimalText mhz_text() const noexcept {
        constexpr std::uint32_t kKhzPerMhz = 1000;
        return infra::DecimalText{v / kKhzPerMhz};
    }

    friend constexpr auto operator<=>(CpuKhz, CpuKhz) = default;
};

struct CpuTickCount {
    TASTY_SEAT_EXEMPT(component);
    std::uint64_t v = 0;
    using affine_count = CpuTickCount;

    [[nodiscard]] constexpr infra::Percent share_of(CpuTickCount whole) const noexcept {
        return infra::Percent::share(v, infra::Percent::Whole{whole.v});
    }

    friend constexpr auto operator<=>(CpuTickCount, CpuTickCount) = default;
};

struct CardMaker {
    TASTY_SEAT_EXEMPT(component);
    std::uint8_t v = 0;

    [[nodiscard]] static Ex<CardMaker> parse(std::string_view text) noexcept;

    [[nodiscard]] infra::HexText hex_text() const noexcept {
        return infra::HexText::zero_padded(v, infra::HexCase::Upper);
    }

    friend constexpr bool operator==(CardMaker, CardMaker) = default;
};

}
