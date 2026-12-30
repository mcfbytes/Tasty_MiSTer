// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "cores/core_grant.h"
#include "cores/boot_ladder.h"
#include "proto/status_bit.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>

#include "cores/cd/cd_census_rows.h"
#include "cores/cd/cd_core.h"
#include "cores/cd/cd_io_indices.h"
#include "cores/cd/cd_profile.h"
#include "cores/cd/cd_tick_periods.h"
#include "cores/core_profile.h"
#include "proto/types.h"
#include "svc/disc/cue_policy.h"
#include "svc/search_policy.h"

namespace mister::cores::manifests {

extern const CoreProfile kMegaCd;

inline constexpr auto kMegaCdServices = std::to_array<LinkDecoderDecl>({
    {
        "megacd.cmd_edge",
        reactor::Cause::Ring,
        &cd::kCdCommandEdge<kMegaCd>,
        reactor::kEveryRound,

        RoundClaim::Never,
    },
    {
        "megacd.service_tick",
        reactor::Cause::Blk,
        &cd::kCdServiceTick<kMegaCd>,
        std::chrono::milliseconds{10},
        RoundClaim::Always,
    },
});

inline constexpr cd::CdTickPeriods kMegaCdTicks{
    .idle = std::chrono::microseconds{13'333},
    .stream = std::chrono::microseconds{10'000},
    .caller = std::chrono::microseconds{10'000},
    .speeds = cd::CdSpeedCount{},
    .speed = {},
};

inline constexpr cd::CdIoIndices kMegaCdIoIndices{
    .data = IoIndex{2},
    .cdda = IoIndex{4},
    .subcode = IoIndex{3},
    .info = std::nullopt,
};

inline constexpr svc::disc::CuePolicy kMegaCdCuePolicy{
    .type_detect = svc::disc::CuePolicy::TypeDetect::Track0Only,
    .offset_op = svc::disc::CuePolicy::OffsetOp::Accumulate,
    .sub_naming = svc::disc::CuePolicy::SubNaming::LastTrackFilename,
    .wav_header_skip = false,
    .sniff_sega_disc_system = true,
    .subcode_shaping = svc::disc::CuePolicy::SubcodeShaping::Interleave,
};

inline constexpr cd::CdProfile kMegaCdProfile{
    .io = kMegaCdIoIndices,
    .cue = kMegaCdCuePolicy,
    .ticks = kMegaCdTicks,

    .row = cd::CdProfile::SegaCddFacts{.crc_start = 0},
};

inline constexpr auto kMegaCdSlots = std::to_array<FileSlot>({
    {.index = IoIndex{0},
     .extensions = "CUECHD",
     .label = "CD",
     .writable = false,
     .required = false,
     .role = SlotRole::Disc,
     .start_mount = StartMount::AsPick},
});

inline constexpr std::array<std::byte, 14> kSegaDiscSystem{
    std::byte{'S'},
    std::byte{'E'},
    std::byte{'G'},
    std::byte{'A'},
    std::byte{'D'},
    std::byte{'I'},
    std::byte{'S'},
    std::byte{'C'},
    std::byte{'S'},
    std::byte{'Y'},
    std::byte{'S'},
    std::byte{'T'},
    std::byte{'E'},
    std::byte{'M'},
};

inline constexpr auto kMegaCdSignatures = std::to_array<SignatureRow>({
    {.offset = 0,
     .magic = kSegaDiscSystem,
     .region = proto::RegionCode{0},
     .why = "req sector-size sniff (megacdd.cpp:285-296): "
            "present => 2048, absent => 2352"},
});

namespace megacd_blank {
using B = std::byte;

inline constexpr std::array<B, 64> kMegaCdIntFormat{{
    B{0x5F}, B{0x5F}, B{0x5F}, B{0x5F}, B{0x5F}, B{0x5F}, B{0x5F}, B{0x5F}, B{0x5F}, B{0x5F},
    B{0x5F}, B{0x00}, B{0x00}, B{0x00}, B{0x00}, B{0x40}, B{0x00}, B{0x7D}, B{0x00}, B{0x7D},
    B{0x00}, B{0x7D}, B{0x00}, B{0x7D}, B{0x00}, B{0x00}, B{0x00}, B{0x00}, B{0x00}, B{0x00},
    B{0x00}, B{0x00}, B{0x53}, B{0x45}, B{0x47}, B{0x41}, B{0x5F}, B{0x43}, B{0x44}, B{0x5F},
    B{0x52}, B{0x4F}, B{0x4D}, B{0x00}, B{0x01}, B{0x00}, B{0x00}, B{0x00}, B{0x52}, B{0x41},
    B{0x4D}, B{0x5F}, B{0x43}, B{0x41}, B{0x52}, B{0x54}, B{0x52}, B{0x49}, B{0x44}, B{0x47},
    B{0x45}, B{0x5F}, B{0x5F}, B{0x5F},
}};

inline constexpr std::array<B, 64> kMegaCdExtFormat{{
    B{0x5F}, B{0x5F}, B{0x5F}, B{0x5F}, B{0x5F}, B{0x5F}, B{0x5F}, B{0x5F}, B{0x5F}, B{0x5F},
    B{0x5F}, B{0x00}, B{0x00}, B{0x00}, B{0x00}, B{0x40}, B{0x1F}, B{0xFD}, B{0x1F}, B{0xFD},
    B{0x1F}, B{0xFD}, B{0x1F}, B{0xFD}, B{0x00}, B{0x00}, B{0x00}, B{0x00}, B{0x00}, B{0x00},
    B{0x00}, B{0x00}, B{0x53}, B{0x45}, B{0x47}, B{0x41}, B{0x5F}, B{0x43}, B{0x44}, B{0x5F},
    B{0x52}, B{0x4F}, B{0x4D}, B{0x00}, B{0x01}, B{0x00}, B{0x00}, B{0x00}, B{0x52}, B{0x41},
    B{0x4D}, B{0x5F}, B{0x43}, B{0x41}, B{0x52}, B{0x54}, B{0x52}, B{0x49}, B{0x44}, B{0x47},
    B{0x45}, B{0x5F}, B{0x5F}, B{0x5F},
}};
}

inline constexpr proto::Lba kMegaCdIntLba{0xF};
inline constexpr proto::Lba kMegaCdExtLba{0x40F};
inline constexpr proto::FileSize kMegaCdFormatOffset{448};

inline constexpr auto kMegaCdBlankRegions = std::to_array<svc::BlankRegion>({
    {.block = kMegaCdIntLba,
     .within = kMegaCdFormatOffset,
     .bytes = megacd_blank::kMegaCdIntFormat},
    {.block = kMegaCdExtLba,
     .within = kMegaCdFormatOffset,
     .bytes = megacd_blank::kMegaCdExtFormat},
});

inline constexpr svc::BlankSaveSpec kMegaCdBlankSave{
    .fill = std::byte{0x00},
    .header = {},
    .regions = kMegaCdBlankRegions,
};

inline constexpr auto kMegaCdBootAssets = std::to_array<BootAsset>({

    {.name = "cd_bios.rom",
     .optional = true,
     .anchor = AssetAnchor::ImageParentDir,
     .dest = WideIoIndex{0},
     .group = BootGroup::First,
     .group_required = true},

    {.name = "boot.rom",
     .optional = true,
     .anchor = AssetAnchor::CoreHome,
     .dest = WideIoIndex{0},
     .group = BootGroup::First,
     .group_required = true},

    {.name = "cd_bios.rom",
     .optional = true,
     .anchor = AssetAnchor::ImageDir,
     .dest = WideIoIndex{0},
     .group = BootGroup::Second},

    {.name = "cart.rom",
     .optional = true,
     .anchor = AssetAnchor::ImageDir,
     .dest = WideIoIndex{0x40},
     .group = BootGroup::Third},
});

inline constexpr StagingPolicy kMegaCdStaging{
    .staged = true,
    .reset_pulse_us = 0,
    .disc_slot = disc_slot_of(kMegaCdSlots),
    .save = SaveMountPolicy{
        .slot = IoIndex{0},
        .bracket = WideIoIndex{5},
    },
};

inline constexpr CoreProfile kMegaCd{
    .kind = CoreKind::MegaCd,
    .name = "MEGACD",
    .rbf = "MegaCD",
    .services = kMegaCdServices,
    .slots = kMegaCdSlots,
    .boot_assets = kMegaCdBootAssets,
    .signatures = kMegaCdSignatures,
    .blank_save = kMegaCdBlankSave,
    .staging = kMegaCdStaging,

    .reset = {.button_reacts = true, .toggle_ejects = true, .remapped = proto::StatusBit{1}},
    .host =
        {.image_rows_no_zip = true,

         .cheats = {.cd_asset_layout = true},

         .disc_folder =
             DiscFolderRule{
                 .slot = kMegaCdStaging.disc_slot,
                 .reach = DiscFolderRule::Reach::Tree
             }},

    .grants = {Grant::Lamp, Grant::Discs},
};

std::unique_ptr<Core> make_megacd(const CoreProfile& p, const CoreGrant& g);

std::unique_ptr<BootLadder> make_megacd_ladder(const CoreProfile& p, const LadderContext& ctx);

}
