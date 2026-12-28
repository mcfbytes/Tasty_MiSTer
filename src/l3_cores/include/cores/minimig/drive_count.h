// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>

#include "hal/types.h"
#include "proto/types.h"

namespace mister::cores::minimig {

enum class ZeroDrives : bool { Unsupported, Supported };

struct DriveCount {
    std::uint8_t v = 0;

    static constexpr std::uint8_t kMost = 4;

    [[nodiscard]] static constexpr DriveCount of_stored(std::byte stored) noexcept {
        const auto last = std::to_integer<std::uint8_t>(stored);
        if (last >= kMost)
            return DriveCount{};
        return DriveCount{static_cast<std::uint8_t>(last + 1u)};
    }

    [[nodiscard]] constexpr std::byte stored() const noexcept {
        return v == 0 ? std::byte{kMost} : std::byte{static_cast<std::uint8_t>(v - 1u)};
    }

    [[nodiscard]] static constexpr DriveCount of_request(hal::LinkWord request) noexcept {
        constexpr unsigned kLastDriveShift = 4;
        constexpr std::byte kLastDriveBits{0x03};
        constexpr std::byte kNoneActive{0x04};
        const std::byte high{request.high_byte()};
        if (zero_support(request) == ZeroDrives::Supported && (high & kNoneActive) != std::byte{})
            return DriveCount{};
        return of_stored((high >> kLastDriveShift) & kLastDriveBits);
    }

    [[nodiscard]] static constexpr ZeroDrives zero_support(hal::LinkWord request) noexcept {
        constexpr std::byte kTakesNone{0x08};
        return (std::byte{request.high_byte()} & kTakesNone) != std::byte{}
            ? ZeroDrives::Supported
            : ZeroDrives::Unsupported;
    }

    [[nodiscard]] constexpr bool holds(proto::DiskUnit unit) const noexcept { return unit.v < v; }

    [[nodiscard]] constexpr bool ends_at(proto::DiskUnit unit) const noexcept {
        return unit.v == v;
    }

    [[nodiscard]] constexpr DriveCount more() const noexcept {
        return DriveCount{std::min(static_cast<std::uint8_t>(v + 1u), kMost)};
    }

    [[nodiscard]] constexpr DriveCount fewer(ZeroDrives zero) const noexcept {
        const std::uint8_t least = zero == ZeroDrives::Supported ? 0 : 1;
        return v > least ? DriveCount{static_cast<std::uint8_t>(v - 1u)} : *this;
    }

    template <class F>
    constexpr void each(F&& f) const {
        for (std::uint8_t unit = 0; unit < v; ++unit)
            f(proto::DiskUnit{unit});
    }

    friend constexpr bool operator==(DriveCount, DriveCount) = default;
};

static_assert(
    DriveCount::of_stored(std::byte{1}) == DriveCount{2}
    && DriveCount::of_stored(std::byte{4}) == DriveCount{}
    && DriveCount{}.stored() == std::byte{4}
    && DriveCount{4}.stored() == std::byte{3}
);
static_assert(
    DriveCount::of_request(hal::LinkWord{0x2800}) == DriveCount{3}
    && DriveCount::of_request(hal::LinkWord{0xC100}) == DriveCount{1}
    && DriveCount::of_request(hal::LinkWord{0x0C00}) == DriveCount{}
    && DriveCount::of_request(hal::LinkWord{0x0400}) == DriveCount{1}
);

}
