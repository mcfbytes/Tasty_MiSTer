// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <chrono>
#include <memory>

#include "cores/boot_ladder.h"
#include "cores/core_grant.h"
#include "cores/core_profile.h"
#include "cores/core.h"
#include "cores/core_window_decl.h"
#include "cores/disk_servant.h"
#include "cores/disk_servant_row.h"
#include "cores/file_slot.h"
#include "cores/ide/ide_bus.h"
#include "cores/ide/cdda_port.h"
#include "cores/ide/ide_channel_row.h"
#include "cores/ide/ide_virtual_header_geometry.h"
#include "cores/ide/ide_poll.h"
#include "cores/ladder_context.h"
#include "cores/minimig/amiga_pad_images.h"
#include "cores/minimig/cd_bridge.h"
#include "cores/minimig/minimig_config_codec.h"
#include "cores/minimig/minimig_config_layout.h"
#include "cores/mgl_drives.h"
#include "cores/minimig/minimig_cd_units.h"
#include "cores/minimig/minimig_core.h"
#include "cores/minimig/minimig_hard_disks.h"
#include "cores/minimig/minimig_option_rows.h"
#include "cores/minimig/minimig_saved_media.h"
#include "cores/minimig/share_wire.h"
#include "cores/minimig/start_game.h"
#include "cores/sector_kick_row.h"
#include "cores/servant_grant.h"
#include "cores/share_host.h"
#include "cores/share_row.h"
#include "infra/opt_ref.h"
#include "proto/disk_protocol.h"
#include "svc/disk_codec.h"
#include "svc/disk_format_row.h"

namespace mister::svc {
class Vfs;
}

namespace mister::cores::manifests {

extern const CoreProfile kMinimig;

inline constexpr auto kMinimigServices = std::to_array<LinkDecoderDecl>({
    {
        "minimig.disk_poll",
        reactor::Cause::Tick,
        &kSectorKick<kMinimig>,
        std::chrono::milliseconds{1},
        RoundClaim::Always,
    },
});

inline constexpr proto::FileSize kMinimigShareBytes = proto::FileSize::of(minimig::kSharePageBytes);

inline constexpr auto kMinimigWindows = std::to_array<CoreWindowDecl>({
    {.region = {0x07FF'4000u, kMinimigShareBytes.v, "minimig-share"}, .feeds_pcm = false},
});

inline constexpr ShareRow kMinimigShareRow{
    .page = {},
    .bytes = kMinimigShareBytes,
    .poll = infra::ParkTimeout{1},
    .default_dir = minimig::kShareDefaultDir,
};

inline constexpr auto kMinimigDiskFormats = std::to_array<svc::DiskFormatRow>({
    {.ext = {},
     .size_bytes = 0,
     .tolerance = 0,
     .magic = {},
     .codec = svc::DiskCodec::Adf,
     .why = "minimig_fdd.cpp:630-648: InsertFloppy opens the picked file and serves its whole "
            "tracks as MFM"},
});

inline constexpr auto kMinimigSlots = std::to_array<FileSlot>({
    {.index = IoIndex{0},
     .extensions = "ADF",
     .label = "df0",
     .writable = true,
     .role = SlotRole::Ladder},
    {.index = IoIndex{1},
     .extensions = "ADF",
     .label = "df1",
     .writable = true,
     .role = SlotRole::Ladder},
    {.index = IoIndex{2},
     .extensions = "ADF",
     .label = "df2",
     .writable = true,
     .role = SlotRole::Ladder},
    {.index = IoIndex{3},
     .extensions = "ADF",
     .label = "df3",
     .writable = true,
     .role = SlotRole::Ladder},
    {.index = minimig::MinimigCore::kKickstartSlot,
     .extensions = "ROM",
     .label = "Kickstart",
     .writable = false,
     .role = SlotRole::Ladder},
    {.index = minimig::MinimigCore::kExtRomSlot,
     .extensions = "ROM",
     .label = "Ext. ROM",
     .writable = false,
     .role = SlotRole::Ladder},
    {.index = minimig::kHdfSlot0,
     .extensions = minimig::kHardFileExtensions,
     .label = "Pri. Master",
     .writable = true,
     .role = SlotRole::Ladder},
    {.index = minimig::kHdfSlot1,
     .extensions = minimig::kHardFileExtensions,
     .label = "Pri. Slave",
     .writable = true,
     .role = SlotRole::Ladder},
    {.index = minimig::kHdfSlot2,
     .extensions = minimig::kHardFileExtensions,
     .label = "Sec. Master",
     .writable = true,
     .role = SlotRole::Ladder},
    {.index = minimig::kHdfSlot3,
     .extensions = minimig::kHardFileExtensions,
     .label = "Sec. Slave",
     .writable = true,
     .role = SlotRole::Ladder},
    {.index = minimig::kCd32Slot,
     .extensions = minimig::kDiscExtensions,
     .label = "CD32 disc",
     .writable = false,
     .role = SlotRole::Ladder},
    {.index = minimig::kCdtvSlot,
     .extensions = minimig::kDiscExtensions,
     .label = "CDTV disc",
     .writable = false,
     .role = SlotRole::Ladder},
    {.index = minimig::kStartCd32Slot,
     .extensions = minimig::kDiscExtensions,
     .label = "Start CD32",
     .writable = false,
     .role = SlotRole::Ladder},
    {.index = minimig::kStartCdtvSlot,
     .extensions = minimig::kDiscExtensions,
     .label = "Start CDTV",
     .writable = false,
     .role = SlotRole::Ladder},
});

inline constexpr auto kMinimigHardDiskFormats = std::to_array<svc::DiskFormatRow>({
    {.ext = {},
     .size_bytes = 0,
     .tolerance = 0,
     .magic = {},
     .codec = svc::DiskCodec::Raw,
     .why = "ide.cpp:1115-1164 ide_open: the image opens raw, read-write when allowed"},
});

inline constexpr auto kMinimigIdeChannels = std::to_array<ide::IdeChannelRow>({
    {.base = ide::kIdeChannel0Base,
     .request = ide::kIdeChannel0Request,
     .task_file_at = ide::kOneChannelTaskFileAt,
     .units = {.master = minimig::kHardDisks[0].unit, .slave = minimig::kHardDisks[1].unit},
     .mounts = ide::MountRule::DiscElseDisk,
     .arms = ide::ArmRule::NextReset},
    {.base = ide::kIdeChannel1Base,
     .request = ide::kIdeChannel1Request,
     .task_file_at = ide::kSecondChannelTaskFileAt,
     .units = {.master = minimig::kHardDisks[2].unit, .slave = minimig::kHardDisks[3].unit},
     .mounts = ide::MountRule::DiscElseDisk,
     .arms = ide::ArmRule::NextReset},
});

inline constexpr ide::IdeBus kMinimigIdeBus{
    .channels = kMinimigIdeChannels,
    .geometry = ide::kVirtualHeaderGeometry,
    .cdda = ide::CddaPort{.request = ide::kIdeCddaRequest, .at = minimig::cd_bridge::kCdda}
};

inline constexpr CoreProfile kMinimig{
    .kind = CoreKind::Minimig,
    .name = "Minimig",
    .alias = "minimigcd",
    .rbf = "Minimig",
    .services = kMinimigServices,
    .slots = kMinimigSlots,
    .boot_assets = {},
    .start = StartRule::None,
    .signatures = {},

    .suppress_reset_status_write = true,

    .selects = {.io = proto::SelectUse::Registers, .fpga = proto::SelectUse::CoreOwned},

    .block_service = BlockService::CoreOwn,

    .disk_formats = kMinimigDiskFormats,

    .option_rows = minimig::kMinimigOptionRows,
    .option_pages = minimig::kMinimigOptionPages,

    .windows = kMinimigWindows,

    .no_stream_role = true,

    .reset =
        {.button_reacts = true,
         .action_reacts = true,
         .ladders = true,
         .restore_boots = true,
         .reapplies_live_config = true,
         .combo_spares_button = true},

    .host =
        {.input_sink = InputSinkId::PacedKeycodes,

         .button_names = "A(Red/Fire),B(Blue),C(Yellow),D(Green),RT,LT,Pause",
         .places_picture = true,
         .shows_own_framebuffer = true,

         .mgl_drives = MglDrives::below(proto::IoIndex{minimig::MinimigCore::kFloppyDrives})
                           .starting({.index = proto::IoIndex{4}, .slot = minimig::kStartCd32Slot})
                           .starting({.index = proto::IoIndex{5}, .slot = minimig::kStartCdtvSlot}),

         .saved_media = infra::OptRef<const ISavedMedia>{minimig::kMinimigSavedMedia}},

    .pad_images = infra::OptRef<const proto::link::IPadEventImages>{minimig::kAmigaPadImages},
    .config_codec = infra::OptRef<const IConfigCodec>{minimig::kMinimigConfigCodec},

    .grants = {Grant::Disk},
    .home_dir = minimig::mm_cfg::kHomeDir,
    .rtc_refresh = std::chrono::seconds{60},

    .share = kMinimigShareRow,
};

std::unique_ptr<Core> make_minimig(const CoreProfile& p, const CoreGrant& g);

std::unique_ptr<BootLadder> make_minimig_ladder(const CoreProfile& p, const LadderContext& ctx);

std::unique_ptr<IShareHost> make_minimig_share_host(const svc::Vfs& vfs, std::string_view root);

std::unique_ptr<IDiskServant> make_minimig_floppy_servant(
    const CoreProfile& p,
    const ServantGrant& g
);

std::unique_ptr<IDiskServant> make_minimig_ide_servant(const CoreProfile& p, const ServantGrant& g);

std::unique_ptr<IDiskServant> make_minimig_cd_servant(const CoreProfile& p, const ServantGrant& g);
inline constexpr auto kMinimigDiskServants = std::to_array<DiskServantRow>({
    {.protocol = proto::DiskProtocol::AmigaFloppy, .make = &make_minimig_floppy_servant},
    {.protocol = proto::DiskProtocol::Ide, .make = &make_minimig_ide_servant},
    {.protocol = proto::DiskProtocol::AmigaCd, .make = &make_minimig_cd_servant},
});

}
