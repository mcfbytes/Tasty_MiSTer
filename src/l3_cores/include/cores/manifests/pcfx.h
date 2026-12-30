// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <memory>

#include "cores/boot_ladder.h"
#include "cores/card_row.h"
#include "cores/core.h"
#include "cores/core_grant.h"
#include "cores/core_profile.h"
#include "cores/pcfx/pcfx_block.h"
#include "cores/pcfx/pcfx_disc_rules.h"
#include "svc/blank_save.h"
#include "svc/disc/cue_policy.h"

namespace mister::cores::manifests {

inline constexpr svc::disc::CuePolicy kPcfxCuePolicy{
    .sub_naming = svc::disc::CuePolicy::SubNaming::ImageOrFirstFile,
    .program = svc::disc::CuePolicy::Program::FileChain,
    .iso_sizing = svc::disc::CuePolicy::IsoSizing::BySize,
    .subcode_shaping = svc::disc::CuePolicy::SubcodeShaping::Symbols,
    .chain_audio_files = true,
};

inline constexpr IoIndex kPcfxBackupSlot{1};
inline constexpr IoIndex kPcfxCardSlot{2};
inline constexpr proto::FileSize kPcfxBackupBytes{32 * 1024};
inline constexpr proto::FileSize kPcfxCardBytes{128 * 1024};

inline constexpr auto kPcfxSlots = std::to_array<FileSlot>({
    {.index = IoIndex{0},
     .extensions = "CUECHDISO",
     .label = "CD-ROM",
     .writable = false,
     .required = false,
     .role = SlotRole::Disc},
    {.index = kPcfxBackupSlot,
     .extensions = "SAV",
     .label = "Backup RAM",
     .writable = true,
     .required = false,
     .role = SlotRole::Save},
    {.index = kPcfxCardSlot,
     .extensions = "BMPFXB",
     .label = "FX-BMP card",
     .writable = true,
     .required = false,
     .role = SlotRole::Save,
     .swap_quiet = pcfx::kSaveQuiet},
});

inline constexpr StagingPolicy kPcfxStaging{
    .staged = true,
    .reset_pulse_us = 0,
    .disc_slot = disc_slot_of(kPcfxSlots),
    .save = SaveMountPolicy{
        .slot = kPcfxBackupSlot,
        .pre_bytes = kPcfxBackupBytes,
        .start_dir = "backup",
    },
};

inline constexpr auto kPcfxBootRecord = std::to_array<std::byte>(
    {std::byte{0x24}, std::byte{0x8A}, std::byte{0xDF}, std::byte{'P'},  std::byte{'C'},
     std::byte{'F'},  std::byte{'X'},  std::byte{'S'},  std::byte{'r'},  std::byte{'a'},
     std::byte{'m'},  std::byte{0x80}, std::byte{0x00}, std::byte{0x01}, std::byte{0x01},
     std::byte{0x00}, std::byte{0x01}, std::byte{0x40}, std::byte{0x00}, std::byte{0x00},
     std::byte{0x01}, std::byte{0xF9}, std::byte{0x03}, std::byte{0x00}, std::byte{0x01},
     std::byte{0x00}, std::byte{0x01}, std::byte{0x00}}
);
inline constexpr auto kPcfxFatHead = std::to_array<std::byte>(
    {std::byte{0xF9}, std::byte{0xFF}, std::byte{0xFF}}
);
inline constexpr auto kPcfxBlankRegions = std::to_array<svc::BlankRegion>({
    {.block = proto::Lba{0}, .within = proto::FileSize{0x80}, .bytes = kPcfxFatHead},
});

inline constexpr auto kPcfxCardRows = std::to_array<CardRow>({
    {.bit = proto::StatusBit{30},
     .act = CardRow::Act::New,
     .slot = kPcfxCardSlot,
     .bytes = kPcfxCardBytes,
     .extension = ".bmp",
     .base = "PCFX"},
    {.bit = proto::StatusBit{2}, .act = CardRow::Act::Eject, .slot = kPcfxCardSlot},
});

inline constexpr CoreProfile kPcfx{
    .kind = CoreKind::Pcfx,
    .name = "PCFX",
    .rbf = "",
    .services = {},
    .slots = kPcfxSlots,
    .boot_assets = {},
    .start_assets = kCoreHomeChain,
    .start = StartRule::Assets,
    .signatures = {},

    .blank_save =
        {.fill = std::byte{0x00}, .header = kPcfxBootRecord, .regions = kPcfxBlankRegions},
    .staging = kPcfxStaging,
    .block_drain_budget = 1,
    .block_sector_floor = proto::SectorFloor::at(pcfx::kBlockSize),
    .no_stream_role = true,
    .reset = {},
    .undeclared_role = SlotRole::Save,
    .host = {.cheats = {.reset_on_mount = false}},
    .disc_rules = infra::OptRef<const svc::disc::IDiscRules>{pcfx::kPcfxDiscRules},
    .grants = {Grant::Discs},
    .card_rows = kPcfxCardRows,
};

std::unique_ptr<Core> make_pcfx(const CoreProfile& p, const CoreGrant& g);

std::unique_ptr<BootLadder> make_pcfx_ladder(const CoreProfile& p, const LadderContext& ctx);

}
