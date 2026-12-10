// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <variant>

#include "infra/error.h"
#include "hal/aperture_node_decl.h"
#include "hal/axi.h"
#include "hal/compatible_blob.h"
#include "hal/doorbell_policy.h"
#include "hal/dt_identity.h"
#include "hal/fabric_access.h"
#include "hal/fact.h"
#include "hal/fact_field.h"
#include "hal/fpga_aperture.h"
#include "hal/irq_pin.h"
#include "hal/kernel_contract.h"
#include "hal/link_timing.h"
#include "hal/memory_model.h"
#include "hal/ocram_decl.h"
#include "hal/ocram_node.h"
#include "hal/phys_region.h"
#include "hal/program_feed.h"
#include "hal/program_geometry.h"
#include "hal/region_id.h"
#include "hal/thread_map.h"
#include "hal/types.h"
#include "hal/video_out_decl.h"
#include "hal/window_decl.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "os/types.h"
#include "os/uio_line_space.h"

namespace mister::hal {

enum class BoardId : std::uint8_t { De10Nano, De25Nano, Zynq7000, SpiSbc };
inline constexpr std::size_t kBoardCount = std::to_underlying(BoardId::SpiSbc) + 1;

inline constexpr FpgaAperture kUnsourcedFpgaMem{
    {os::PhysAddr{0u}, regions::kLenUnsourced, "unsourced"},
    0u,
    FabricAddr{}
};

inline constexpr std::array<FpgaAperture, kBoardCount> kBoardApertures{{
    {{kFpgaMemBase, 0x2000'0000u, "fpga-ddr"}, kFpgaMemMask, kFpgaMemFabricBase},
    {{os::PhysAddr{0xA000'0000u}, 0x2000'0000u, "fpga-ddr"},
     0x1FFF'FFFFu,
     FabricAddr{0x2000'0000u}},
    kUnsourcedFpgaMem,
    kUnsourcedFpgaMem,
}};

struct PairInWindow {
    WindowId window;
    Fact<std::uint32_t> gpo;
    Fact<std::uint32_t> gpi;
};

struct PairInLw {
    LwOffset gpo;
    LwOffset gpi;
    LwOffset stat;
};

using PairPlacement = std::variant<std::monostate, PairInWindow, PairInLw>;
static_assert(std::variant_size_v<PairPlacement> == 3, "PairPlacement: one name per arm");

struct BoardProfile {
    TASTY_SEAT_EXEMPT(const_shared);
    BoardId id;
    std::string_view model;
    std::span<const std::string_view> compatible;
    std::span<const WindowDecl> windows;

    PairPlacement pair;

    WindowId lw_window;

    Fact<OcramDecl> ocram_window;

    FpgaAperture fpga_mem;

    std::span<const RegionDecl> regions;

    Fact<os::F2hLineCount> f2h_lines;
    DoorbellPolicy doorbells;

    std::span<const IrqPin> irq_pins;

    VideoOutDecl video;
    KernelContract kernel;

    const ThreadMap& threads;
    os::CpuId main_cpu;

    bool verified;

    LinkTiming timing;
    MemoryModel memory;
    ProgramFeed program;

    FabricAccess access;
    DtIdentity dt_identity;
};

constexpr FactStanding fact_standing(const BoardProfile& profile, FactField f) noexcept {
    switch (f) {
        case FactField::GpoOffset:
        case FactField::GpiOffset: {
            const auto* win = std::get_if<PairInWindow>(&profile.pair);

            if (win == nullptr)
                return FactStanding::Measured;
            return f == FactField::GpoOffset ? win->gpo.standing() : win->gpi.standing();
        }
        case FactField::VideoTransmitter:
            return profile.video.transmitter.standing();
        case FactField::TimingWordNs:
            return profile.timing.word_ns.standing();
        case FactField::TimingBeatNs:
            return profile.timing.beat_ns.standing();
        case FactField::TimingBaseRoundNs:
            return profile.timing.base_round_ns.standing();
        case FactField::TimingSleepNs:
            return profile.timing.sleep_ns.standing();
        case FactField::TimingRoundBudgetWords:
            return profile.timing.round_budget_words.standing();
        case FactField::TimingAckSoftSpins:
            return profile.timing.ack_soft_spins.standing();
        case FactField::TimingAckTimeoutNs:
            return profile.timing.ack_timeout_ns.standing();
        case FactField::MemoryFpgaDdr:
            return profile.memory.fpga_ddr.standing();
        case FactField::MemoryWriteCombine:
            return profile.memory.write_combine.standing();
        case FactField::ProgramChunkBytes:
        case FactField::ProgramQuantum:
        case FactField::ProgramAlign:
        case FactField::LoadQuiesceMs:
        case FactField::LoadSettleMs:
            return profile.program.standing(f);
        case FactField::TimingLoadBudgetWords:
            return profile.timing.load_budget_words.standing();
        case FactField::VideoScanoutBlock:
            return profile.video.scanout.standing();
        case FactField::MemoryApertureMap:
            return profile.memory.aperture_map.standing();
        case FactField::VideoOutput:
            return profile.video.output.standing();
        case FactField::OcramWindow:
            return profile.ocram_window.standing();
        case FactField::F2hLines:
            return profile.f2h_lines.standing();
        case FactField::VideoScaler:
            return profile.video.scaler.filters.standing();
    }
    return FactStanding::Unmeasured;
}

constexpr bool fact_measured(const BoardProfile& profile, FactField f) noexcept {
    return fact_standing(profile, f) == FactStanding::Measured;
}

constexpr bool fully_measured(const BoardProfile& profile) noexcept {
    for (std::size_t i = 0; i < kFactFieldCount; ++i) {
        if (!fact_measured(profile, static_cast<FactField>(i)))
            return false;
    }
    return true;
}

constexpr bool regions_on_their_side(const BoardProfile& profile) noexcept {
    const FpgaAperture& ap = profile.fpga_mem;
    for (const RegionDecl& d : profile.regions) {
        const PhysRegion& r = d.region;
        if ((d.side == ApertureSide::OwnNode) == d.uio_name.empty())
            return false;
        if (r.len == regions::kLenUnsourced)
            continue;
        if (ap.region.len == 0)
            return false;
        if (d.side == ApertureSide::OwnNode) {
            if (r.end() > ap.region.phys && r.phys < ap.region.end())
                return false;
        } else if (d.side == ApertureSide::Below) {
            if (r.end() > ap.region.phys)
                return false;
        } else if (
            r.phys < ap.region.phys
            || !span_fits<std::uint64_t>(r.phys.offset_from(ap.region.phys), r.len, ap.region.len)
        ) {
            return false;
        }
    }
    return true;
}

constexpr const WindowDecl& window(const BoardProfile& profile, WindowId id) noexcept {
    return profile.windows[static_cast<std::size_t>(id)];
}

constexpr PhysRegion lw_region(const BoardProfile& profile) noexcept {
    const auto i = static_cast<std::size_t>(profile.lw_window);
    if (profile.access == FabricAccess::Proven || i >= profile.windows.size())
        return PhysRegion{os::PhysAddr{0u}, 0u, "unsourced-lw"};
    return profile.windows[i].region;
}

constexpr OcramNode ocram_node(const BoardProfile& profile) noexcept {
    const Ex<OcramDecl> decl = profile.ocram_window.resolve(
        ERR_SITE(),
        fact_ordinal(FactField::OcramWindow)
    );
    if (!decl)
        return OcramNode{};
    return OcramNode{
        .decl = *decl,
        .path = profile.access == FabricAccess::Proven ? OcramMapPath::NodeOnly
                                                       : OcramMapPath::NodeThenDevMem
    };
}

constexpr const PhysRegion& region(const BoardProfile& profile, RegionId id) noexcept {
    return row_of(profile.regions, id).region;
}

constexpr os::UioLineSpace doorbell_nodes(const BoardProfile& profile) noexcept {

    const auto lines = profile.f2h_lines.resolve(ERR_SITE(), fact_ordinal(FactField::F2hLines));
    const std::optional<os::F2hLine> last = lines ? lines->last() : std::nullopt;
    if (!last)
        return {.node_prefix = profile.kernel.doorbell_prefix};
    return {
        .node_prefix = profile.kernel.doorbell_prefix,
        .pool_first = profile.doorbells.first_f2h,
        .first_node = profile.doorbells.vsync_line.next(),
        .last_node = *last
    };
}

constexpr bool renounces_dev_mem(const BoardProfile& profile) noexcept {
    return profile.access == FabricAccess::Proven;
}

constexpr ApertureNodeDecl aperture_node(const BoardProfile& profile) noexcept {
    return {
        .uio_name = profile.kernel.ddr_aperture,
        .base = profile.fpga_mem.region.phys,
        .map = profile.memory.aperture_map,
        .dev_mem = renounces_dev_mem(profile) ? DevMem::Renounced : DevMem::Kept
    };
}

inline constexpr const char* kCompatiblePath = "/proc/device-tree/compatible";

inline constexpr const char* kModelPath = "/proc/device-tree/model";

[[nodiscard]] Ex<CompatibleBlob> read_compatible(const char* path);

[[nodiscard]] Ex<const BoardProfile*> select_board(const CompatibleBlob& blob);

[[nodiscard]] Ex<DtModelText> read_dt_model(const char* path);

[[nodiscard]] Ex<void> assert_dt_identity(const BoardProfile& profile, std::string_view dt_model);

}
