// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "hal/reg_field.h"
#include "os/types.h"
#include "svc/video/cec_types.h"

namespace mister::svc::video {

struct CecHeader;

struct CecRoute {
    CecLogicalAddress from{};
    CecLogicalAddress to = CecLogicalAddress::broadcast();

    [[nodiscard]] constexpr CecHeader header() const noexcept;

    [[nodiscard]] constexpr bool reaches(CecLogicalAddress self) const noexcept {
        return to == self || to == CecLogicalAddress::broadcast();
    }

    friend constexpr bool operator==(CecRoute, CecRoute) = default;
};

struct CecHeader {
    std::uint8_t v = 0;
    static constexpr hal::RegField<std::uint8_t> kSource{.lsb = 4, .mask = 0x0F};
    static constexpr hal::RegField<std::uint8_t> kDestination{.lsb = 0, .mask = 0x0F};

    [[nodiscard]] static constexpr CecHeader of(CecRoute r) noexcept {
        return CecHeader{r.from.placed_in(kSource, r.to.placed_in(kDestination, 0))};
    }

    [[nodiscard]] constexpr CecRoute route() const noexcept {
        return CecRoute{CecLogicalAddress::in(kSource, v), CecLogicalAddress::in(kDestination, v)};
    }

    [[nodiscard]] constexpr adv7513::RegWrite written_to(os::I2cReg reg) const noexcept {
        return adv7513::RegWrite{reg, v};
    }

    friend constexpr bool operator==(CecHeader, CecHeader) = default;
};

constexpr CecHeader CecRoute::header() const noexcept {
    return CecHeader::of(*this);
}

static_assert(CecHeader{0x4F}.route().header() == CecHeader{0x4F}, "the header round-trips");

}
