// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <compare>
#include <cstdint>

#include "proto/types.h"
#include "svc/disc/track.h"
#include "svc/msf.h"

namespace mister::cores::mac {

struct CdAddress {
    std::uint32_t v = 0;

    static constexpr std::uint32_t kMask = 0xF'FFFF;

    [[nodiscard]] static constexpr CdAddress of(proto::Lba at) noexcept {
        return CdAddress{at.v & kMask};
    }

    [[nodiscard]] static constexpr CdAddress of_msf(svc::Msf at) noexcept {
        return CdAddress{frames_(at) & kMask};
    }

    [[nodiscard]] static constexpr CdAddress of_absolute_msf(svc::Msf at) noexcept {
        const std::uint32_t frames = frames_(at);
        const std::uint32_t pregap = svc::disc::kRedBookPregap.v;
        return CdAddress{(frames >= pregap ? frames - pregap : 0) & kMask};
    }

    [[nodiscard]] constexpr proto::Lba lba() const noexcept { return proto::Lba{v}; }

    [[nodiscard]] constexpr CdAddress plus(proto::BlockCount n) const noexcept {
        return CdAddress{(v + n.v) & kMask};
    }

    [[nodiscard]] constexpr CdAddress back(proto::BlockCount n) const noexcept {
        return CdAddress{v > n.v ? v - n.v : 0};
    }

    [[nodiscard]] constexpr CdAddress since(CdAddress base) const noexcept {
        return CdAddress{(v - base.v) & kMask};
    }

    [[nodiscard]] constexpr bool steps_to(CdAddress stop, proto::BlockCount n) const noexcept {
        return v + n.v >= stop.v;
    }

    [[nodiscard]] constexpr svc::Msf msf() const noexcept {
        constexpr std::uint32_t kLastMinute = 99;
        constexpr std::uint32_t kSecondBits = 0x7F;
        const std::uint32_t minute = v >= kLastMinute * svc::kFramesPerMinute
            ? kLastMinute
            : v / svc::kFramesPerMinute;
        const std::uint32_t rest = v - minute * svc::kFramesPerMinute;
        return svc::Msf{
            static_cast<std::uint8_t>(minute),
            static_cast<std::uint8_t>((rest / svc::kFramesPerSecond) & kSecondBits),
            static_cast<std::uint8_t>(rest % svc::kFramesPerSecond),
        };
    }

    friend constexpr bool operator==(CdAddress, CdAddress) = default;
    friend constexpr auto operator<=>(CdAddress, CdAddress) = default;

private:
    [[nodiscard]] static constexpr std::uint32_t frames_(svc::Msf at) noexcept {
        return at.m * svc::kFramesPerMinute + at.s * svc::kFramesPerSecond + at.f;
    }
};

static_assert(CdAddress{445'499}.msf() == svc::Msf{98, 59, 74});
static_assert(CdAddress{445'500}.msf() == svc::Msf{99, 0, 0});
static_assert(CdAddress{450'000}.msf() == svc::Msf{99, 60, 0});

}
