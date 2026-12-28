// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "cores/core_grant.h"
#include "cores/boot_ladder.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>

#include "cores/cd/cd_census_rows.h"
#include "cores/cd/cd_core.h"
#include "cores/cd/cd_io_indices.h"
#include "cores/cd/cd_profile.h"
#include "cores/cd/cd_quirk_row.h"
#include "cores/cd/cd_tick_periods.h"
#include "cores/core_profile.h"
#include "cores/cd/saturn_cue.h"
#include "cores/cd/saturn_disc_rules.h"
#include "infra/opt_ref.h"
#include "svc/disc/disc_rules.h"
#include "svc/search_policy.h"

namespace mister::cores::manifests {

extern const CoreProfile kSaturn;

inline constexpr auto kSaturnServices = std::to_array<LinkDecoderDecl>({
    {
        "saturn.cmd_edge",
        reactor::Cause::Ring,
        &cd::kCdCommandEdge<kSaturn>,
        std::chrono::milliseconds{1},
        RoundClaim::Always,
    },
    {
        "saturn.service_tick",
        reactor::Cause::Tick,
        &cd::kCdServiceTick<kSaturn>,
        std::chrono::milliseconds{1},
        RoundClaim::Always,
    },
});

inline constexpr cd::CdTickPeriods kSaturnTicks{
    .idle = std::chrono::microseconds{13'333},
    .stream = std::chrono::microseconds{13'333},
    .caller = std::chrono::microseconds{1'000},
    .speeds = cd::CdSpeedCount{3},
    .speed = {
        std::chrono::microseconds{16'667},
        std::chrono::microseconds{13'333},
        std::chrono::microseconds{6'667},
        {}
    },
};

inline constexpr cd::CdIoIndices kSaturnIoIndices{
    .data = IoIndex{8},
    .cdda = std::nullopt,
    .subcode = std::nullopt,
    .info = IoIndex{0xC},
};

inline constexpr auto kSaturnQuirks = std::to_array<cd::CdQuirkRow>({
    {.offset = 0x20, .id = "T-8126H", .quirk = cd::CdQuirk::TocStartsAtIndex1},
    {.offset = 0x20, .id = "T-8120G", .quirk = cd::CdQuirk::TocStartsAtIndex1},
    {.offset = 0x20, .id = "T-8112H", .quirk = cd::CdQuirk::TocStartsAtIndex1},
    {.offset = 0x20, .id = "T-99901G", .quirk = cd::CdQuirk::TocStartsAtIndex1},
    {.offset = 0x20, .id = "T-8112G", .quirk = cd::CdQuirk::TocStartsAtIndex1},
    {.offset = 0x20, .id = "T-5008H", .quirk = cd::CdQuirk::ReadSkipsSeek},
    {.offset = 0x20, .id = "T-10609G", .quirk = cd::CdQuirk::ReadSkipsSeek},
});

inline constexpr cd::CdProfile kSaturnProfile{
    .io = kSaturnIoIndices,
    .cue = cd::saturn::kSaturnCuePolicy,
    .ticks = kSaturnTicks,
    .row = cd::CdProfile::SaturnFacts{.quirks = kSaturnQuirks},
};

inline constexpr auto kSaturnSlots = std::to_array<FileSlot>({
    {.index = IoIndex{0},
     .extensions = "CUECHD",
     .label = "Insert Disc",
     .writable = false,
     .required = false,
     .role = SlotRole::Disc},
    {.index = IoIndex{1},
     .extensions = "SAV",
     .label = "Mount Backup RAM",
     .writable = true,
     .required = false,
     .role = SlotRole::Save,
     .opens_zip = true},
});

inline constexpr auto kSaturnWindows = std::to_array<CoreWindowDecl>({
    {.region = {0x1100'0000u, 0x0000'4000u, "saturn-cd-buf"}, .feeds_pcm = false},
});

inline constexpr std::string_view kSaturnDiscWords[] = {"disc"};

inline constexpr auto kSaturnBootAssets = std::to_array<BootAsset>({
    {.name = "cd_bios.rom",
     .optional = true,
     .anchor = AssetAnchor::ImageDir,
     .dest = WideIoIndex{0},
     .group = BootGroup::First},
    {.name = "cd_bios.rom",
     .optional = true,
     .anchor = AssetAnchor::ImageParentDir,
     .dest = WideIoIndex{0},
     .group = BootGroup::First},
    {.name = "boot.rom",
     .optional = true,
     .anchor = AssetAnchor::CoreHome,
     .dest = WideIoIndex{0},
     .group = BootGroup::First},
});

namespace saturn_blank {
consteval std::array<std::byte, 128> make_record() {
    constexpr std::string_view kText = "BackUpRam Format";
    std::array<std::byte, 128> out{};
    for (std::size_t rep = 0; rep < 4; ++rep) {
        for (std::size_t i = 0; i < kText.size(); ++i) {
            out[rep * 32 + 2 * i + 1] = static_cast<std::byte>(kText[i]);
        }
    }
    return out;
}

inline constexpr std::array<std::byte, 128> kRecord = make_record();

inline constexpr proto::Lba kSecondCopyLba{128};
inline constexpr std::array<svc::BlankRegion, 1> kSecondCopy{
    {{.block = kSecondCopyLba, .within = {}, .bytes = kRecord}}
};
}

inline constexpr svc::BlankSaveSpec kSaturnBlankSave{
    .fill = std::byte{0x00},
    .header = saturn_blank::kRecord,
    .regions = saturn_blank::kSecondCopy,
};

inline constexpr StagingPolicy kSaturnStaging{
    .staged = true,
    .reset_pulse_us = 0,
    .disc_slot = disc_slot_of(kSaturnSlots),
    .save = SaveMountPolicy{
        .slot = IoIndex{1},
        .bracket = WideIoIndex{4},
        .disc_words = kSaturnDiscWords,
        .load_bytes = proto::FileSize{64 * 1024},
    },
};

inline constexpr CoreProfile kSaturn{
    .kind = CoreKind::Saturn,
    .name = "Saturn",
    .rbf = "",
    .services = kSaturnServices,
    .slots = kSaturnSlots,
    .boot_assets = kSaturnBootAssets,
    .signatures = {},
    .blank_save = kSaturnBlankSave,
    .staging = kSaturnStaging,
    .windows = kSaturnWindows,

    .reset = {.toggle_reacts = true, .button_reacts = true, .ladders = true},
    .host =
        {.image_rows_no_zip = true,

         .cheats = {.reset_on_mount = false}},
    .disc_rules = infra::OptRef<const svc::disc::IDiscRules>{cd::kSaturnDiscRules},

    .grants = {Grant::Lamp, Grant::Discs},
};

std::unique_ptr<Core> make_saturn(const CoreProfile& p, const CoreGrant& g);

std::unique_ptr<BootLadder> make_saturn_ladder(const CoreProfile& p, const LadderContext& ctx);

}
