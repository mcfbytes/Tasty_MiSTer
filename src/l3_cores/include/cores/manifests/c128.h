// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <memory>

#include "cores/core_profile.h"
#include "cores/core_window_decl.h"
#include "cores/disk_mirror.h"
#include "cores/manifests/c64.h"
#include "cores/c64/c64_core.h"
#include "proto/reset_terms.h"
#include "proto/status_bit.h"
#include "svc/gcr_format_rows.h"

namespace mister::cores::manifests {

inline constexpr proto::ResetTerms kC128ResetTerms = c64::kResetTerms.with_held(
    proto::StatusBit{123}
);

inline constexpr auto kC128Windows = std::to_array<CoreWindowDecl>({
    {.region = {kC64Windows[0].region.offset, kC64DriveHalf.low_word(), "c128-drive8"},
     .feeds_pcm = false},
    {.region = {kC64Windows[1].region.offset, kC64DriveHalf.low_word(), "c128-drive9"},
     .feeds_pcm = false},
});

inline constexpr std::array<FileSlot, 2> kC128Slots{{
    {.index = IoIndex{0},
     .extensions = "D64G64D71G71D81T64",
     .label = "Mount #8",
     .writable = true,
     .role = SlotRole::Drive,
     .mount_index_form = MountIndexForm::ImageCaps,
     .mirror =
         DiskMirror{
             .at = {.slot = CoreWindowSlot{0}, .offset = WindowOffset{0}},
             .room = kC64DriveHalf
         }},
    {.index = IoIndex{1},
     .extensions = "D64G64D71G71D81T64",
     .label = "Mount #9",
     .writable = true,
     .role = SlotRole::Drive,
     .mount_index_form = MountIndexForm::ImageCaps,
     .mirror = DiskMirror{
         .at = {.slot = CoreWindowSlot{1}, .offset = WindowOffset{0}},
         .room = kC64DriveHalf
     }},
}};

inline constexpr CoreProfile kC128{
    .kind = CoreKind::C128,
    .name = "C128",
    .rbf = "",
    .services = {},
    .slots = kC128Slots,
    .boot_assets = {},
    .signatures = {},
    .disk_formats = svc::kGcrFormatRows,
    .windows = kC128Windows,
    .host_bits = kC64HostBits,
    .undeclared_role = SlotRole::Save,
    .host = {.save_row = kC64SaveRow},
    .largest_save = c64::kEasyFlashImageBytes,
};

std::unique_ptr<Core> make_c128(const CoreProfile& p, const CoreGrant& g);

}
