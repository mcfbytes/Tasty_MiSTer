// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>

#include "hal/aperture_region.h"
#include "hal/fabric_span.h"
#include "hal/phys_region.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "os/types.h"

namespace mister::hal {

struct FabricRegion;

struct FpgaAperture {
    PhysRegion region{};
    std::uint32_t mask = 0;

    FabricAddr fabric_base;

    [[nodiscard]] constexpr bool sourced() const noexcept { return region.len != 0; }

    [[nodiscard]] constexpr std::optional<os::PhysAddr> translate(FabricBytes off) const noexcept {
        if (!sourced())
            return std::nullopt;
        return (FabricAddr{} + off).folded_into(region.phys, mask);
    }

    [[nodiscard]] constexpr Ex<ApertureRegion> region_of(const FabricRegion& row) const;

    [[nodiscard]] constexpr Ex<ApertureRegion> resolve(
        os::PhysAddr addr,
        std::uint64_t len,
        const char* name = "load-window"
    ) const {
        if (!sourced())
            return std::unexpected(Error{Errc::dt_missing, ERR_SITE(), 0});
        if (len == 0)
            return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
        const std::uint64_t extent = region.len;
        if (addr < region.phys || !span_fits(addr.offset_from(region.phys), len, extent)) {
            return std::unexpected(addr.refusal(Errc::aperture_range, ERR_SITE()));
        }
        return ApertureRegion{PhysRegion{addr, static_cast<std::size_t>(len), name}};
    }

    [[nodiscard]] constexpr FabricSpan fabric_span() const noexcept {
        if (!sourced())
            return {};
        const std::optional<FabricBytes> extent = FabricBytes::of(os::MapLength{region.len});
        const std::optional<FabricAddr> end = extent ? fabric_base.checked_advanced(*extent)
                                                     : std::nullopt;
        if (!end)
            return {};
        return FabricSpan{.base = fabric_base, .end = *end};
    }

    [[nodiscard]] constexpr std::optional<FabricBytes> fabric_offset_of(
        FabricAddr addr
    ) const noexcept {
        if (!fabric_span().contains(addr))
            return std::nullopt;
        return addr - fabric_base;
    }

    [[nodiscard]] constexpr std::optional<FabricAddr> fabric_of(os::PhysAddr addr) const noexcept {
        if (fabric_span().empty() || addr < region.phys || addr >= region.end())
            return std::nullopt;
        const std::optional<os::MapLength> past = addr.past(region.phys);
        const std::optional<FabricBytes> off = past ? FabricBytes::of(*past) : std::nullopt;
        if (!off)
            return std::nullopt;
        return fabric_base + *off;
    }

    [[nodiscard]] consteval std::optional<FabricAddr> declared_core_name(os::PhysAddr a) const {
        if (!sourced())
            return std::nullopt;
        if (const std::optional<os::MapLength> into = a.past(region.phys)) {
            const std::optional<FabricBytes> off = FabricBytes::of(*into);
            return off ? fabric_base.checked_advanced(*off) : std::nullopt;
        }
        const std::optional<os::MapLength> under = region.phys.past(a);
        const std::optional<FabricBytes> back = under ? FabricBytes::of(*under) : std::nullopt;
        if (!back || *back > fabric_base - FabricAddr{})
            return std::nullopt;
        return fabric_base - *back;
    }

    [[nodiscard]] constexpr Ex<os::PhysAddr> physical_of(FabricAddr addr) const;
};

constexpr std::optional<os::PhysAddr> FabricAddr::physical_in(
    const FpgaAperture& aperture
) const noexcept {
    const std::optional<FabricBytes> off = aperture.fabric_offset_of(*this);
    if (!off)
        return std::nullopt;
    return off->past(aperture.region.phys);
}

[[nodiscard]] constexpr Ex<os::PhysAddr> FpgaAperture::physical_of(FabricAddr addr) const {
    if (!sourced())
        return std::unexpected(Error{Errc::dt_missing, ERR_SITE(), 0});
    const std::optional<os::PhysAddr> at = addr.physical_in(*this);
    if (!at)
        return std::unexpected(addr.refusal(Errc::aperture_range, ERR_SITE()));
    return at.value_or(os::PhysAddr{});
}

}
