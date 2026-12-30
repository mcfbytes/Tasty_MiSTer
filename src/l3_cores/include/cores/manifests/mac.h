// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <chrono>
#include <memory>

#include "cores/control_slot.h"
#include "cores/core_grant.h"
#include "cores/core_profile.h"
#include "cores/core.h"
#include "cores/file_slot.h"
#include "cores/mac/mac_windows.h"
#include "cores/mac/ring_ether_window.h"
#include "cores/repulse_rule.h"
#include "cores/slot_servant_row.h"
#include "svc/disk_format_row.h"
#include "svc/gcr_format_rows.h"
#include "svc/storage_backend.h"

namespace mister::cores::manifests {

inline constexpr auto kMacControlSlots = std::to_array<ControlSlot>({
    {.slot = mac::kToolboxSlot,
     .root = ControlSlot::Root::SharedFolder,
     .subdir = "shared",
     .announce = ControlSlot::Announce::WhenDirectory},
    {.slot = mac::kChangerSlot,
     .root = ControlSlot::Root::CoreHome,
     .subdir = "CD3",
     .announce = ControlSlot::Announce::Always},
});

inline constexpr auto kIIeCardFormats = std::to_array<svc::DiskFormatRow>(
    {{.ext = {},
      .codec = svc::DiskCodec::Woz525,
      .why = "iigs_disk.cpp slot_kind case 3",
      .converted = svc::ConvertedImage::ReadOnly}}
);
inline constexpr auto kMacLcSlots = std::to_array<FileSlot>({
    {.index = IoIndex{8},
     .extensions = "WOZDSKDO PO NIB2MG",
     .label = "",
     .writable = true,
     .role = SlotRole::Drive,
     .disk_formats = kIIeCardFormats},
    {.index = IoIndex{9},
     .extensions = "WOZDSKDO PO NIB2MG",
     .label = "",
     .writable = true,
     .role = SlotRole::Drive,
     .disk_formats = kIIeCardFormats},
});

inline constexpr RepulseRule kMacRepulse{
    .slot = mac::kCdSlot,
    .after = std::chrono::seconds{60},
    .unread_reads = ReadCount{1}
};

inline constexpr CoreProfile kMacLc{
    .kind = CoreKind::MacLc,
    .name = "MACLC",
    .alias = "maciivi",
    .rbf = "MacLC",
    .services = {},
    .slots = kMacLcSlots,
    .boot_assets = {},
    .signatures = {},

    .block_sector_floor = proto::SectorFloor::at(proto::BlockSize{svc::disc::kRawFrameBytes}),
    .undeclared_role = SlotRole::Save,
    .grants = {Grant::Servants},
    .lba_windows = mac::kMacWindows,
    .control_slots = kMacControlSlots,
    .repulse = kMacRepulse,
    .rtc_zone = os::ZoneReading::InForce,
    .default_image_ext = "nvr",
};

inline constexpr CoreProfile kMacPlus{
    .kind = CoreKind::MacPlus,
    .name = "MACPLUS",
    .rbf = "",
    .services = {},
    .slots = {},
    .boot_assets = {},
    .signatures = {},
    .block_sector_floor = proto::SectorFloor::at(proto::BlockSize{svc::disc::kRawFrameBytes}),
    .disk_formats = svc::kGcrFormatRows,
    .undeclared_role = SlotRole::Save,
    .grants = {Grant::Servants},
    .lba_windows = mac::kMacCdWindows,
    .repulse = kMacRepulse,
    .rtc_zone = os::ZoneReading::InForce,
    .default_image_ext = "nvr",
};

inline constexpr CoreProfile kMacQuadra800{
    .kind = CoreKind::MacQuadra800,
    .name = "MacQuadra800",
    .rbf = "",
    .services = {},
    .slots = {},
    .boot_assets = {},
    .signatures = {},
    .block_sector_floor = proto::SectorFloor::at(proto::BlockSize{svc::disc::kRawFrameBytes}),
    .disk_formats = svc::kGcrFormatRows,
    .undeclared_role = SlotRole::Save,
    .grants = {Grant::Servants},
    .lba_windows = mac::kMacCommandWindows,
    .control_slots = kMacControlSlots,
    .rtc_zone = os::ZoneReading::InForce,
    .default_image_ext = "nvr",
};

inline constexpr CoreProfile kMacPpc7300{
    .kind = CoreKind::MacPpc7300,
    .name = "MacPPC7300",
    .rbf = "",
    .services = {},
    .slots = {},
    .boot_assets = {},
    .signatures = {},
    .block_sector_floor = proto::SectorFloor::at(proto::BlockSize{svc::disc::kRawFrameBytes}),
    .disk_formats = svc::kGcrFormatRows,
    .windows = mac::kRingEtherWindows,
    .undeclared_role = SlotRole::Save,
    .grants = {Grant::Servants},
    .lba_windows = mac::kMacCommandWindows,
    .control_slots = kMacControlSlots,
    .rtc_zone = os::ZoneReading::InForce,
    .default_image_ext = "nvr",
};

inline constexpr CoreProfile kLbMacTwo{
    .kind = CoreKind::MacLbTwo,
    .name = "lbmactwo",
    .rbf = "",
    .services = {},
    .slots = {},
    .boot_assets = {},
    .signatures = {},
    .disk_formats = svc::kGcrFormatRows,
    .undeclared_role = SlotRole::Save,
};

std::unique_ptr<Core> make_mac(const CoreProfile& p, const CoreGrant& g);

std::unique_ptr<svc::IStorageBackend> make_mac_toolbox(const SlotServantTerms& t);
std::unique_ptr<svc::IStorageBackend> make_mac_cd(const SlotServantTerms& t);
std::unique_ptr<svc::IStorageBackend> make_mac_cd_drive(const SlotServantTerms& t);
std::unique_ptr<svc::IStorageBackend> make_mac_changer(const SlotServantTerms& t);

inline constexpr auto kMacSlotServants = std::to_array<SlotServantRow>({
    {.slot = mac::kToolboxSlot, .make = &make_mac_toolbox},
    {.slot = mac::kCdSlot, .make = &make_mac_cd},
    {.slot = mac::kChangerSlot, .make = &make_mac_changer},
});

inline constexpr auto kMacCommandSlotServants = std::to_array<SlotServantRow>({
    {.slot = mac::kToolboxSlot, .make = &make_mac_toolbox},
    {.slot = mac::kCdSlot, .make = &make_mac_cd_drive},
    {.slot = mac::kChangerSlot, .make = &make_mac_changer},
});
inline constexpr auto kMacCdSlotServants = std::to_array<SlotServantRow>({
    {.slot = mac::kCdSlot, .make = &make_mac_cd},
});

}
