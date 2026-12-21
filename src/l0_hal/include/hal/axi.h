// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <utility>

#include "infra/byte_offset.h"
#include "infra/error.h"
#include "infra/ordinal_rows.h"
#include "os/mmio_region.h"
#include "hal/phys_region.h"
#include "hal/region_decl.h"
#include "hal/region_id.h"
#include "hal/reg_word.h"
#include "infra/prelude.h"
#include "hal/types.h"
#include "os/types.h"

namespace mister::hal {

namespace regions {

inline constexpr std::size_t kLenUnsourced = 0;

inline constexpr PhysRegion kVideoFb{os::PhysAddr{0x2200'0000u}, 0x0080'0000u, "video-fb"};

inline constexpr PhysRegion kScalerOut{os::PhysAddr{0x2000'0000u}, 0x0060'0000u, "scaler-out"};

inline constexpr PhysRegion kNicMailbox{os::PhysAddr{0x1FF0'0000u}, 0x0001'0000u, "nic-mailbox"};

struct CatalogRow {
    RegionId id;
    PhysRegion region;
};

inline constexpr std::array<CatalogRow, kRegionCount> kCatalog{{
    {RegionId::NicMailbox, kNicMailbox},
    {RegionId::VideoFb, kVideoFb},
    {RegionId::ScalerOut, kScalerOut},
}};
static_assert(
    infra::rows_are_ordinal<kRegionCount>(kCatalog, &CatalogRow::id),
    "catalog row i must name RegionId i, one row per RegionId"
);

constexpr bool catalog_names_are_distinct() noexcept {
    for (std::size_t i = 0; i < kRegionCount; ++i) {
        if (kCatalog[i].region.name.empty())
            return false;
        for (std::size_t j = i + 1; j < kRegionCount; ++j) {
            if (kCatalog[i].region.name == kCatalog[j].region.name)
                return false;
        }
    }
    return true;
}

static_assert(
    catalog_names_are_distinct(),
    "every regions:: catalog row needs a name, and no two may share one — a "
    "duplicate resolves the wrong row in a by-name window lookup"
);

inline constexpr std::array<RegionDecl, kRegionCount> kUnsourced = [] {
    std::array<RegionDecl, kRegionCount> r{};
    for (const CatalogRow& c : kCatalog) {
        row_of(r, c.id) = RegionDecl{
            .region = PhysRegion{os::PhysAddr{0u}, kLenUnsourced, c.region.name},
            .side = ApertureSide::Inside
        };
    }
    return r;
}();

}

constexpr bool regions_well_formed(std::span<const RegionDecl> r) noexcept {
    if (r.size() != kRegionCount)
        return false;
    for (const regions::CatalogRow& c : regions::kCatalog) {
        const std::string_view have = row_of(r, c.id).region.name;
        if (have.empty() || have != c.region.name)
            return false;
    }
    return true;
}

inline constexpr os::PhysAddr kLwBridgeBase{0xFF20'0000u};
inline constexpr std::size_t kLwBridgeSize = 0x0020'0000u;

inline constexpr os::PhysAddr kFpgaMemBase{0x2000'0000u};
inline constexpr std::uint32_t kFpgaMemMask = 0x1FFF'FFFFu;

inline constexpr FabricAddr kFpgaMemFabricBase{0x2000'0000u};

namespace detail {

struct MappedRegs {
    os::MmioRegion pages;
    std::size_t lead = 0;
    bool via_uio = false;
};

[[nodiscard]] Ex<MappedRegs> map_registers(os::PhysAddr phys, std::size_t len);

[[nodiscard]] Ex<MappedRegs> map_lw_registers(PhysRegion lw, LwOffset off, LwExtent len);

[[nodiscard]] Ex<MappedRegs> map_named(
    std::string_view uio_name,
    os::PhysAddr phys,
    std::size_t len
);

[[nodiscard]] Ex<MappedRegs> map_node(std::string_view uio_name, os::MapLength len);

std::uint32_t regs_read(const volatile void* base, std::size_t byte_off);
void regs_write(volatile void* base, std::size_t byte_off, std::uint32_t v);

void regs_write64(volatile void* base, std::size_t byte_off, std::uint64_t v);

std::uint32_t regs_read(const volatile void* base, infra::ByteOffset at);
void regs_write(volatile void* base, infra::ByteOffset at, std::uint32_t v);
void regs_write(volatile void* base, infra::ByteOffset at, RegWord word);
void regs_write64(volatile void* base, infra::ByteOffset at, std::uint64_t v);

void regs_fence() noexcept;

inline volatile void* regs_advance(volatile void* p, std::size_t n) noexcept {
    return reinterpret_cast<volatile std::byte*>(p) + n;
}

}

}
