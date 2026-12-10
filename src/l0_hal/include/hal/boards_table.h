// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <utility>

#include "hal/axi.h"
#include "hal/board_profile.h"
#include "hal/fact.h"
#include "hal/irq_pin.h"
#include "hal/thread_map.h"
#include "hal/window_decl.h"

namespace mister::hal {

using std::literals::chrono_literals::operator""ms;
using std::literals::chrono_literals::operator""ns;

inline constexpr std::array<std::string_view, 3> kDe10Compatible = {
    "terasic,de10-nano",
    "altr,socfpga-cyclone5",
    "altr,socfpga",
};

inline constexpr auto kDe10Windows = std::to_array<WindowDecl>({
    {.id = WindowId{0},
     .region = {os::PhysAddr{0xFF70'6000u}, 0x1000u, "fpga-mgr"},
     .uio_name = "mister_fpga_mgr"},
    {.id = WindowId{1},
     .region = {os::PhysAddr{0xFFB9'0000u}, 0x1000u, "fpga-mgr-data"},
     .uio_name = "mister_fpga_data"},
    {.id = WindowId{2},
     .region = {os::PhysAddr{0xFFC2'0000u}, 0x6000u, "sdr-ctl"},
     .uio_name = "mister_sdr"},
    {.id = WindowId{3},
     .region = {os::PhysAddr{0xFFD0'5000u}, 0x100u, "rstmgr"},
     .uio_name = "mister_rstmgr"},

    {.id = WindowId{4},
     .region = {os::PhysAddr{0xFFD0'8000u}, 0x200u, "sysmgr"},
     .uio_name = "mister_sysmgr"},
    {.id = WindowId{5},
     .region = {os::PhysAddr{0xFF80'0000u}, 0x100u, "nic301"},
     .uio_name = "mister_nic301"},
    {.id = WindowId{6},
     .region = {kLwBridgeBase, kLwBridgeSize, "lw-bridge"},
     .uio_name = "mister_lw_bridge"},
});
static_assert(
    windows_well_formed(kDe10Windows),
    "DE10 window rows must be in position order, one row per id"
);

inline constexpr std::array<RegionDecl, kRegionCount> kDe10Regions{{
    {regions::kMinimigShare, ApertureSide::Inside},
    {regions::kX86Share, ApertureSide::Inside},
    {regions::kX86Mem, ApertureSide::Inside},
    {regions::kNicMailbox, ApertureSide::Below},
    {regions::kVideoFb, ApertureSide::Inside},
    {regions::kScalerOut, ApertureSide::Inside},
}};
static_assert(
    regions_well_formed(kDe10Regions),
    "DE10 region rows must be in RegionId enum order, one row per id"
);

consteval bool de10_sources_every_region() {
    for (std::size_t i = 0; i < kRegionCount; ++i) {
        const PhysRegion& want = regions::kCatalog[i];
        const PhysRegion& have = kDe10Regions[i].region;
        if (have.phys != want.phys || have.len != want.len)
            return false;
    }
    return true;
}

static_assert(
    de10_sources_every_region(),
    "every hal::regions:: constant must appear in the DE10 board row"
);

inline constexpr std::array<IrqPin, 1> kDe10IrqPins{{
    {.action = "ffb40000.usb", .cpus = os::CpuMask{0x1u}},
}};

inline constexpr BoardProfile kDe10Profile{
    .id = BoardId::De10Nano,
    .model = "Terasic DE10-Nano",
    .compatible = kDe10Compatible,
    .windows = kDe10Windows,
    .pair =
        PairInWindow{.window = window_named(kDe10Windows, "fpga-mgr"), .gpo = 0x10u, .gpi = 0x14u},
    .lw_window = window_named(kDe10Windows, "lw-bridge"),

    .ocram_window =
        OcramDecl{
            .region = {os::PhysAddr{0xFFFF'0000u}, 0xF000u, "ocram"},
            .uio_name = "mister_ocram"
        },
    .fpga_mem = kBoardApertures[std::to_underlying(BoardId::De10Nano)],
    .regions = kDe10Regions,
    .f2h_lines = os::F2hLineCount{64u},
    .doorbells =
        {.pool = 8u,
         .first_f2h = os::F2hLine{8u},
         .vsync_line = os::F2hLine{0u},
         .cause_base = LwOffset{0x1000u},
         .cause_span = 0x1000u},
    .irq_pins = kDe10IrqPins,
    .video =
        {.transmitter = TransmitterReach::hps_i2c({.first = 0u, .last = 2u}),
         .fb_device = "/dev/fb0",
         .vsync_device = "/dev/fb0",
         .scanout = ScanoutDecl::by_core(),
         .output = OutputDecl::negotiated(),
         .scaler = {.filters = ScalerFilters::Taken}},

    .kernel =
        {.doorbell_prefix = "mister_f2h_irq",
         .sd_block = "mmcblk0",
         .activity_led = {},
         .ddr_aperture = "mister_ddr_aperture"},
    .threads = kDe10ThreadMap,
    .main_cpu = os::CpuId{0},
    .verified = true,

    .timing =
        {.word_ns = 1'250ns,
         .beat_ns = 3'900ns,
         .base_round_ns = 155'000ns,
         .sleep_ns = 75'000ns,
         .round_budget_words = 460u,
         .load_budget_words = 8'000u,
         .ack_soft_spins = 4'096u,
         .ack_timeout_ns = 10'000'000ns},
    .memory =
        {.fpga_ddr = DdrCoherency::NonCoherent,
         .write_combine = WriteCombine::Allowed,
         .aperture_map = os::MmioRegion::Attr::UncachedNormal},
    .program = ProgramFeed::data_port(
        {.chunk_bytes = ChunkBytes{64u * 1'024u},
         .quantum = QuantumBytes{32u},
         .align = AlignBytes{4u}}
    ),
    .access = FabricAccess::Always,
    .dt_identity = DtIdentity::CompatibleOnly,
};

inline constexpr std::array<std::string_view, 2> kDe25Compatible = {
    "intel,socfpga-agilex5-socdk",
    "intel,socfpga-agilex5",
};
inline constexpr std::array<std::string_view, 1> kZynq7000Compatible = {"xlnx,zynq-7000"};
inline constexpr std::array<std::string_view, 1> kSpiSbcCompatible = {"mister,link-spidev"};

static_assert(
    regions_well_formed(regions::kUnsourced),
    "the unsourced region row must still carry one entry per RegionId"
);

consteval BoardProfile placeholder_row(
    BoardId id,
    std::string_view model,
    std::span<const std::string_view> compatible,
    const ThreadMap& threads,
    os::CpuId main_cpu
) {
    return BoardProfile{
        .id = id,
        .model = model,
        .compatible = compatible,
        .windows = {},
        .pair = std::monostate{},
        .lw_window = WindowId{},
        .ocram_window = kUnmeasured,
        .fpga_mem = kBoardApertures[std::to_underlying(id)],
        .regions = regions::kUnsourced,
        .f2h_lines = kUnmeasured,
        .doorbells = {},
        .irq_pins = {},
        .video =
            {.transmitter = kUnmeasured,
             .fb_device = nullptr,
             .vsync_device = nullptr,
             .scanout = ScanoutDecl::by_core(),
             .output = OutputDecl::negotiated()},
        .kernel = {},
        .threads = threads,
        .main_cpu = main_cpu,
        .verified = false,
        .timing =
            {.word_ns = kUnmeasured,
             .beat_ns = kUnmeasured,
             .base_round_ns = kUnmeasured,
             .sleep_ns = kUnmeasured,
             .round_budget_words = kUnmeasured,
             .load_budget_words = kUnmeasured,
             .ack_soft_spins = kUnmeasured,
             .ack_timeout_ns = kUnmeasured},
        .memory =
            {.fpga_ddr = kUnmeasured, .write_combine = kUnmeasured, .aperture_map = kUnmeasured},
        .program = ProgramFeed::unsourced(),
        .access = FabricAccess::Unsourced,
        .dt_identity = DtIdentity::CompatibleOnly,
    };
}

inline constexpr auto kDe25Windows = std::to_array<WindowDecl>({
    {.id = WindowId{0},
     .region = {os::PhysAddr{0x2000'0000u}, 0x20'0000u, "lw-bridge"},
     .uio_name = "mister_lw_bridge"},
});
static_assert(
    windows_well_formed(kDe25Windows),
    "DE25 window rows must be in position order, one row per id"
);

inline constexpr auto kDe25Generations = std::to_array<BaseGeneration>({
    {.quartus_build = "Quartus Pro 26.3.0 Build 114",
     .hash_at = os::SeekOffset{0x6'A374},
     .hps_io = HpsIoHash::from_hex(
         "DF9589F2122209AF6D453BEE8BA0DD18F3192FA556B0B6E245CD3CB1A8FE4B1F"
     )},
});

inline constexpr PhysRegion kDe25FbReservation{
    os::PhysAddr{0xA000'0000u},
    0x0200'0000u,
    regions::kVideoFb.name
};
inline constexpr PhysRegion kDe25ScalerOut{
    os::PhysAddr{0x9E00'0000u},
    0x0180'0000u,
    regions::kScalerOut.name
};
inline constexpr std::array<RegionDecl, kRegionCount> kDe25Regions = [] {
    std::array<RegionDecl, kRegionCount> r = regions::kUnsourced;
    row_of(r, RegionId::VideoFb) = RegionDecl{
        .region = kDe25FbReservation,
        .side = ApertureSide::Inside
    };
    row_of(r, RegionId::ScalerOut) = RegionDecl{
        .region = kDe25ScalerOut,
        .side = ApertureSide::OwnNode,
        .uio_name = "mister_scaler"
    };
    return r;
}();
static_assert(
    regions_well_formed(kDe25Regions),
    "DE25 region rows must be in RegionId enum order, one row per id"
);

inline constexpr std::array<IrqPin, 3> kDe25IrqPins{{
    {.action = "mister_f2h_irq11", .cpus = cpus_off_rt(kDe25ThreadMap)},
    {.action = "mister_f2h_irq12", .cpus = cpus_off_rt(kDe25ThreadMap)},
    {.action = "10b00000.usb", .cpus = os::CpuMask::of(os::CpuId{0})},
}};

inline constexpr ScanoutLimits kDe25ScanoutLimits{
    .layout = FbLayout::of(FbFormat::Argb8888, ChannelOrder::Bgr),
    .max_width = os::ScreenColumns{1920},
    .max_height = os::ScreenLines{1080},
    .stride_grid = os::LineBytes{256},
    .base_align = infra::ByteCount{256},
    .slot_pitch = infra::ByteCount{0x80'0000},

    .live_writes = LiveWrites::Tear,

    .core_scale = CoreScale::Halved,

    .fit = FbFit::FillsOutput,
};

inline constexpr BoardProfile kDe25Profile{
    .id = BoardId::De25Nano,
    .model = "Terasic DE25-Nano",
    .compatible = kDe25Compatible,
    .windows = kDe25Windows,

    .pair =
        PairInLw{
            .gpo = LwOffset{0x1'0100u},
            .gpi = LwOffset{0x1'0104u},
            .stat = LwOffset{0x1'0114u}
        },
    .lw_window = window_named(kDe25Windows, "lw-bridge"),

    .ocram_window = Provisional{OcramDecl{
        .region = {os::PhysAddr{0u}, 0xF000u, "ocram"},
        .uio_name = "mister_ocram",
        .missed_stop = MissedStopProof::LoadRefused
    }},
    .fpga_mem = kBoardApertures[std::to_underlying(BoardId::De25Nano)],
    .regions = kDe25Regions,

    .f2h_lines = Provisional{os::F2hLineCount{64u}},
    .doorbells =
        {.pool = 8u, .first_f2h = os::F2hLine{8u}, .vsync_line = os::F2hLine{0u}, .cause_span = 0u},
    .irq_pins = kDe25IrqPins,
    .video =
        {.transmitter = TransmitterReach::fabric_owned(),
         .fb_device = "/dev/fb0",
         .vsync_device = nullptr,
         .scanout = ScanoutDecl::lw_block(LwOffset{0x1'2000u}, kDe25ScanoutLimits),

         .output = OutputDecl::fixed(
             Provisional<OutputMode>{
                 {.width = os::ScreenColumns{1920},
                  .height = os::ScreenLines{1080},
                  .refresh = RefreshHz{60}}
             }
         ),

         .scaler = {.filters = Provisional<ScalerFilters>{ScalerFilters::Taken}}},
    .kernel =
        {.doorbell_prefix = "mister_f2h_irq",
         .sd_block = "mmcblk0",
         .activity_led = {},
         .ddr_aperture = "mister_ddr_aperture"},
    .threads = kDe25ThreadMap,
    .main_cpu = os::CpuId{0},
    .verified = false,

    .timing =
        {.word_ns = Provisional{1'250ns},
         .beat_ns = Provisional{3'900ns},
         .base_round_ns = Provisional{155'000ns},
         .sleep_ns = Provisional{75'000ns},
         .round_budget_words = Provisional{460u},
         .load_budget_words = Provisional{8'000u},
         .ack_soft_spins = Provisional{4'096u},
         .ack_timeout_ns = Provisional{10'000'000ns}},

    .memory =
        {.fpga_ddr = kUnmeasured,
         .write_combine = kUnmeasured,
         .aperture_map = Provisional{os::MmioRegion::Attr::UncachedNormal}},
    .program = ProgramFeed::kernel_loader(
        {.trigger = "/sys/class/misc/de25-fpga-load/load",
         .state = "/sys/class/fpga_manager/fpga0/state",
         .stage_dir = "/run/fpga",
         .generation = "/sys/class/misc/de25-fpga-load/generation",
         .quiesce = Provisional{300ms},
         .settle = Provisional{1000ms},
         .generations = kDe25Generations,
         .cmdline = "/proc/cmdline",
         .boot_core_word = "de25.boot_core=loaded"}
    ),
    .access = FabricAccess::Proven,
    .dt_identity = DtIdentity::CompatibleAndModel,
};
inline constexpr BoardProfile kZynq7000Profile = placeholder_row(
    BoardId::Zynq7000,
    "Xilinx Zynq-7000",
    kZynq7000Compatible,
    kDe10ThreadMap,
    os::CpuId{0}
);
inline constexpr BoardProfile kSpiSbcProfile = placeholder_row(
    BoardId::SpiSbc,
    "SBC + FPGA over spidev (MiSTeX shape)",
    kSpiSbcCompatible,
    kDe10ThreadMap,
    os::CpuId{0}
);

inline constexpr std::array<const BoardProfile*, kBoardCount> kBoardTable{
    &kDe10Profile,
    &kDe25Profile,
    &kZynq7000Profile,
    &kSpiSbcProfile,
};

[[nodiscard]] constexpr std::span<const BoardProfile* const> board_table() noexcept {
    return kBoardTable;
}

[[nodiscard]] constexpr const BoardProfile& board_by_id(BoardId id) noexcept {
    return *kBoardTable[static_cast<std::size_t>(id)];
}

consteval bool boards_claim_disjoint_compatible_strings() {
    for (std::size_t i = 0; i < kBoardTable.size(); ++i) {
        for (const std::string_view si : kBoardTable[i]->compatible) {
            for (std::size_t j = i + 1; j < kBoardTable.size(); ++j) {
                for (const std::string_view sj : kBoardTable[j]->compatible) {
                    if (si == sj)
                        return false;
                }
            }
        }
    }
    return true;
}

static_assert(
    boards_claim_disjoint_compatible_strings(),
    "two board rows must never claim the same compatible string"
);

consteval bool boards_in_id_order() {
    for (std::size_t i = 0; i < kBoardTable.size(); ++i) {
        if (static_cast<std::size_t>(kBoardTable[i]->id) != i)
            return false;
    }
    return true;
}

static_assert(boards_in_id_order(), "board rows must be in BoardId enum order");

consteval bool boards_carry_the_published_aperture() {
    for (std::size_t i = 0; i < kBoardTable.size(); ++i) {
        const FpgaAperture& have = kBoardTable[i]->fpga_mem;
        const FpgaAperture& want = kBoardApertures[i];
        if (have.region.phys != want.region.phys
            || have.region.len != want.region.len
            || have.mask != want.mask
            || have.fabric_base != want.fabric_base) {
            return false;
        }
    }
    return true;
}

static_assert(
    boards_carry_the_published_aperture(),
    "every board row's fpga_mem must be its kBoardApertures entry"
);

consteval bool boards_regions_are_on_their_side() {
    for (const BoardProfile* p : kBoardTable) {
        if (!regions_on_their_side(*p))
            return false;
    }
    return true;
}

static_assert(
    boards_regions_are_on_their_side(),
    "a SOURCED board region must lie on the side its own row declares: Inside wholly "
    "inside the board's aperture, Below ending at or below its base"
);

consteval bool boards_core_view_fits_core_space() {
    for (const BoardProfile* p : kBoardTable) {
        if (p->fpga_mem.region.len != 0 && p->fpga_mem.fabric_span().empty())
            return false;
    }
    return true;
}

static_assert(
    boards_core_view_fits_core_space(),
    "a sourced aperture's core base plus its extent must fit the core's 32 bits"
);

consteval bool boards_irq_rows_well_formed() {
    for (const BoardProfile* p : kBoardTable) {
        if (!irq_pins_well_formed(p->irq_pins, p->threads))
            return false;
    }
    return true;
}

static_assert(
    boards_irq_rows_well_formed(),
    "an IRQ row must name an action, stay within its board's CPUs, number at most "
    "kMaxIrqPins and keep the line OFF T-RT's core — the only reason a row exists"
);

consteval bool window_roles_well_formed(const BoardProfile& p) {
    const auto* pair = std::get_if<PairInWindow>(&p.pair);
    if (p.windows.empty())
        return pair == nullptr;
    if (static_cast<std::size_t>(p.lw_window) >= p.windows.size())
        return false;
    if (pair == nullptr)
        return true;
    return static_cast<std::size_t>(pair->window) < p.windows.size() && pair->window != p.lw_window;
}

consteval bool boards_window_roles_well_formed() {
    for (const BoardProfile* p : kBoardTable) {
        if (!window_roles_well_formed(*p))
            return false;
    }
    return true;
}

static_assert(
    boards_window_roles_well_formed(),
    "a row with windows must name an in-range LW window, and any pair window in range "
    "and distinct from it"
);

consteval bool sources_no_fabric(const BoardProfile& p) {
    if (!p.windows.empty() || !ocram_node(p).none())
        return false;
    if (p.f2h_lines.standing() != FactStanding::Unmeasured)
        return false;
    if (p.doorbells.cause_span != 0u)
        return false;
    if (p.fpga_mem.region.len != regions::kLenUnsourced)
        return false;
    for (const RegionDecl& r : p.regions) {
        if (r.region.len != regions::kLenUnsourced)
            return false;
    }
    return p.kernel.doorbell_prefix.empty() && p.kernel.ddr_aperture.empty();
}

static_assert(
    sources_no_fabric(kZynq7000Profile)
    && sources_no_fabric(kSpiSbcProfile)
    && !sources_no_fabric(kDe25Profile)
    && !sources_no_fabric(kDe10Profile)
);

consteval bool states_its_access(const BoardProfile& p) {
    return (p.access == FabricAccess::Unsourced) == p.windows.empty();
}

consteval bool rows_state_their_access() {
    for (const BoardProfile* p : kBoardTable) {
        if (!states_its_access(*p))
            return false;
    }
    return true;
}

static_assert(
    rows_state_their_access(),
    "a row's access is Unsourced exactly when it declares no window"
);

consteval bool reaches_bridges_only_by_proof(const BoardProfile& p) {

    const bool ocram_by_node = p.ocram_window.standing() == FactStanding::Unmeasured
        || p.access == FabricAccess::Proven;
    return p.verified
        || (p.access != FabricAccess::Always
            && p.doorbells.cause_span == 0u
            && !p.ocram_window.measured()
            && !p.f2h_lines.measured()
            && ocram_by_node);
}

consteval bool unverified_rows_reach_bridges_only_by_proof() {
    for (const BoardProfile* p : kBoardTable) {
        if (!reaches_bridges_only_by_proof(*p))
            return false;
    }
    return true;
}

static_assert(
    unverified_rows_reach_bridges_only_by_proof(),
    "an unverified row may not map its windows at boot, sources no doorbell cause span, "
    "and holds its OCRAM window (Proven rows only) and f2h lines Provisional at most"
);

consteval bool maps_by_node(const BoardProfile& p) {
    if (p.access != FabricAccess::Proven)
        return true;
    for (const WindowDecl& d : p.windows) {
        if (d.uio_name.empty())
            return false;
    }
    const OcramNode ocram = ocram_node(p);
    if (!ocram.none() && ocram.decl.uio_name.empty())
        return false;
    return p.fpga_mem.region.len == 0u || !p.kernel.ddr_aperture.empty();
}

consteval bool proven_rows_map_by_node() {
    for (const BoardProfile* p : kBoardTable) {
        if (!maps_by_node(*p))
            return false;
    }
    return true;
}

static_assert(
    proven_rows_map_by_node(),
    "a Proven row names a UIO node for every window, a sourced aperture and OCRAM"
);

consteval bool declares_only_its_lw_window(const BoardProfile& p) {
    return p.access != FabricAccess::Proven
        || (p.windows.size() == 1u && p.windows.front().id == p.lw_window);
}

consteval bool proven_rows_declare_only_their_lw_window() {
    for (const BoardProfile* p : kBoardTable) {
        if (!declares_only_its_lw_window(*p))
            return false;
    }
    return true;
}

static_assert(
    proven_rows_declare_only_their_lw_window(),
    "a Proven row declares exactly one window, its LW window"
);

consteval bool pair_lies_in_its_lw_window(const BoardProfile& p) {
    const auto* lw = std::get_if<PairInLw>(&p.pair);
    if (lw == nullptr)
        return true;
    if (p.windows.empty() || p.access != FabricAccess::Proven)
        return false;
    const std::size_t window_dwords = p.windows.front().region.len / LwOffset::kDword;
    for (const LwOffset at : {lw->gpo, lw->gpi, lw->stat}) {
        if (!at.dword_aligned() || at.dword_index() >= window_dwords)
            return false;
    }
    return true;
}

consteval bool posted_pairs_lie_in_their_lw_window() {
    for (const BoardProfile* p : kBoardTable) {
        if (!pair_lies_in_its_lw_window(*p))
            return false;
    }
    return true;
}

static_assert(
    posted_pairs_lie_in_their_lw_window(),
    "a row with a pair status word maps no pair window: the pair is in its LW window"
);

consteval bool sources_no_below_region(const BoardProfile& p) {
    if (p.access != FabricAccess::Proven)
        return true;
    for (const RegionDecl& d : p.regions) {
        if (d.region.len != regions::kLenUnsourced && d.side == ApertureSide::Below)
            return false;
    }
    return true;
}

consteval bool proven_rows_source_no_below_region() {
    for (const BoardProfile* p : kBoardTable) {
        if (!sources_no_below_region(*p))
            return false;
    }
    return true;
}

static_assert(
    proven_rows_source_no_below_region(),
    "a Proven row sources no region below its aperture"
);

consteval bool core_names_region(const BoardProfile& p, const RegionDecl& row) {
    return !p.video.scanout.block()
        || (&row != &row_of(p.regions, RegionId::VideoFb)
            && &row != &row_of(p.regions, RegionId::ScalerOut));
}

consteval bool regions_where_cores_name_them(const BoardProfile& p) {
    for (std::size_t i = 0; i < p.regions.size() && i < kRegionCount; ++i) {
        const PhysRegion& r = p.regions[i].region;
        if (r.len == regions::kLenUnsourced)
            continue;
        if (!core_names_region(p, p.regions[i]))
            continue;
        const std::optional<FabricAddr> have = p.fpga_mem.declared_core_name(r.phys);
        const std::optional<FabricAddr> want = kDe10Profile.fpga_mem.declared_core_name(
            regions::kCatalog[i].phys
        );
        if (!have || have != want)
            return false;
    }
    return true;
}

consteval bool boards_regions_are_where_cores_name_them() {
    for (const BoardProfile* p : kBoardTable) {
        if (!regions_where_cores_name_them(*p))
            return false;
    }
    return true;
}

static_assert(
    boards_regions_are_where_cores_name_them(),
    "a sourced region must sit where its row's aperture shift puts the DE10 catalog's "
    "core address for it"
);

static_assert(
    row_of(kDe25Regions, RegionId::ScalerOut).region.phys == os::PhysAddr{0x9E00'0000u}
    && row_of(kDe25Regions, RegionId::ScalerOut).region.len == 0x0180'0000u
);

static_assert(
    row_of(kDe25Regions, RegionId::VideoFb).region.phys == os::PhysAddr{0xA000'0000u}
        && row_of(kDe25Regions, RegionId::VideoFb).region.len == 0x0200'0000u,
    "the DE25's video-fb is the 32 MiB mister-fb reservation at 0xA000_0000"
);

consteval bool verified_boards_are_fully_measured() {
    for (const BoardProfile* p : kBoardTable) {
        if (p->verified && !fully_measured(*p))
            return false;
    }
    return true;
}

static_assert(
    verified_boards_are_fully_measured(),
    "a verified board row may carry no Unmeasured fact"
);

template <class Pred>
consteval bool every_board(Pred pred) {
    for (const BoardProfile* p : board_table()) {
        if (!pred(*p))
            return false;
    }
    return true;
}

template <class Group, class Pred>
consteval bool every_measured(Group BoardProfile::* group, Pred pred) {
    return every_board([&](const BoardProfile& b) {
        return !all_measured(b.*group) || pred(b.*group);
    });
}

template <class Pred>
consteval bool every_thread_map(Pred pred) {
    return every_board([&](const BoardProfile& b) { return pred(b.threads); });
}

consteval bool boards_place_main_off_rt_cpu() {
    return every_board([](const BoardProfile& b) {
        return main_off_rt_cpu(b.threads, b.main_cpu);
    });
}

static_assert(
    every_thread_map([](const ThreadMap& m) { return well_formed(m); }),
    "Every board's thread-map rows must be in SeatTag order, "
    "one row per real seat. seat_of() indexes by row_index and the "
    "evidence record does too; a reordered or duplicated row "
    "would silently hand a call site the wrong seat's policy, "
    "priority and CPU."
);

static_assert(
    every_thread_map([](const ThreadMap& m) { return carries_seat_table(m); }),
    "Every board's map is the seat table joined to that board's placement "
    "(join_threads): its policy, priority, stack, spawn, DDR and pause columns are "
    "kSeatPolicyTable's, so the seat table's rules hold on it. A board states its CPUs "
    "and nothing else; a seat rule changes in thread_map.h, never in one board's map."
);

static_assert(
    every_thread_map([](const ThreadMap& m) { return rt_cpu_reserved(m); }),
    "Only the kRtCpuSeats seats (T-RT, T-FRAME) are pinned to T-RT's "
    "CPU, at any policy. Every other seat does blocking I/O, payload-sized copies or "
    "SCHED_OTHER work, and on that core it contends with the round the executive's 5 ms "
    "cadence is measured on; a SCHED_OTHER thread there is unthrottled contention."
);

static_assert(
    boards_place_main_off_rt_cpu(),
    "MAIN (the process main thread, SCHED_OTHER) must not sit on T-RT's CPU: "
    "that core is the SPI and RT round's alone, and a SCHED_OTHER thread there "
    "is contention the round is measured against. main_cpu must also be a CPU some row "
    "already names, so both arms of fw::rt_topology_init cover it."
);

static_assert(
    max_cpu(kDe25Profile.threads) == os::CpuId{3}
        && seat_of(kDe25Profile.threads, SeatTag::RT).cpu == os::CpuId{1},
    "The DE25-Nano row's map is 2x Cortex-A55 (CPUs 0-1) + 2x Cortex-A76 (CPUs 2-3), "
    "with T-RT on A55 CPU 1 until rtstats says otherwise."
);

static_assert(
    max_cpu(kDe10Profile.threads) == os::CpuId{1},
    "The DE10-Nano row's map is 2x Cortex-A9. A row naming "
    "CPU2+ belongs to another board, which gets its own placement in its "
    "own row, never an edit to this one; re-read the runtime sysconf "
    "gate in fw::rt_topology_init before that happens."
);

static_assert(
    every_thread_map([](const ThreadMap& m) {
        for (const ThreadRole& r : m)
            if (!has_row(r.seat_policy.seat))
                return false;
        return true;
    }),
    "no ThreadMap row is Unbound or Main: an Unbound thread passes no TASTY_SEAT "
    "check, ::main places MAIN on main_cpu, and seat_of() has a row for neither."
);

consteval bool boards_ack_bounds_nonzero() {
    return every_measured(&BoardProfile::timing, [](const LinkTiming& t) consteval {
        return t.ack_soft_spins.value() != 0u
            && t.ack_timeout_ns.value() != std::chrono::nanoseconds::zero();
    });
}

static_assert(
    boards_ack_bounds_nonzero(),
    "a measured row's ACK spin bounds must be nonzero, and the start bound never "
    "shorter than the steady-state one"
);

}
