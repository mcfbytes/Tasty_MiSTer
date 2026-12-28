// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <memory>

#include "cores/core_profile.h"
#include "cores/manifests/c64.h"
#include "cores/c64/c64_core.h"
#include "proto/reset_terms.h"
#include "proto/status_bit.h"
#include "svc/gcr_format_rows.h"

namespace mister::cores::manifests {

inline constexpr proto::ResetTerms kC128ResetTerms = c64::kResetTerms.with_held(
    proto::StatusBit{123}
);

inline constexpr std::array<FileSlot, 2> kC128Slots{{
    {.index = IoIndex{0},
     .extensions = "D64G64D71G71D81T64",
     .label = "Mount #8",
     .writable = true,
     .role = SlotRole::Drive,
     .mount_index_form = MountIndexForm::ImageCaps},
    {.index = IoIndex{1},
     .extensions = "D64G64D71G71D81T64",
     .label = "Mount #9",
     .writable = true,
     .role = SlotRole::Drive,
     .mount_index_form = MountIndexForm::ImageCaps},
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
    .host_bits = kC64HostBits,
    .undeclared_role = SlotRole::Save,
    .largest_save = c64::kEasyFlashImageBytes,
};

std::unique_ptr<Core> make_c128(const CoreProfile& p, const CoreGrant& g);

}
