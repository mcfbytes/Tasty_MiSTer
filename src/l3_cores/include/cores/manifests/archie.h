// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <chrono>
#include <memory>
#include <string_view>

#include "cores/archie/archie_config_codec.h"
#include "cores/archie/archie_core.h"
#include "cores/archie/archie_ctrl.h"
#include "cores/archie/archie_option.h"
#include "cores/boot_ladder.h"
#include "cores/core_grant.h"
#include "cores/core_profile.h"
#include "cores/core.h"
#include "cores/disk_servant.h"
#include "cores/disk_servant_row.h"
#include "cores/ide/ide_bus.h"
#include "cores/ide/ide_channel_row.h"
#include "cores/ide/ide_header_geometry.h"
#include "cores/ide/ide_poll.h"
#include "cores/input_sink_id.h"
#include "cores/option_row.h"
#include "cores/sector_kick_row.h"
#include "proto/disk_protocol.h"
#include "proto/types.h"
#include "proto/user_io/poll_shape.h"
#include "svc/disk_format_row.h"

namespace mister::cores {
struct ServantGrant;
}

namespace mister::cores::manifests {

extern const CoreProfile kArchie;

inline constexpr auto kArchieServices = std::to_array<LinkDecoderDecl>({
    {"archie.ide_poll",
     reactor::Cause::Tick,
     &kSectorKick<kArchie>,
     std::chrono::milliseconds{1},
     RoundClaim::Always},
});

inline constexpr auto kArchieSlots = std::to_array<FileSlot>({
    {.index = archie::ArchieCore::kFloppy0Slot,
     .extensions = "ADF",
     .label = "Floppy 0",
     .writable = true,
     .via_slot_service = true},
    {.index = archie::ArchieCore::kFloppy1Slot,
     .extensions = "ADF",
     .label = "Floppy 1",
     .writable = true,
     .via_slot_service = true},
    {.index = archie::ArchieCore::kHdd0Slot,
     .extensions = "HDF",
     .label = "HDD 0",
     .writable = true,
     .role = SlotRole::Ladder},
    {.index = archie::ArchieCore::kHdd1Slot,
     .extensions = "HDF",
     .label = "HDD 1",
     .writable = true,
     .role = SlotRole::Ladder},
    {.index = archie::ArchieCore::kRomSlot,
     .extensions = "ROM",
     .label = "OS ROM",
     .writable = false,
     .role = SlotRole::Ladder},
});

inline constexpr auto kArchieAspectNames = std::to_array<std::string_view>(
    {"Original", "Full Screen", "[ARC1]", "[ARC2]"}
);
inline constexpr auto kArchieScaleNames = std::to_array<std::string_view>(
    {"Normal", "V-Integer", "HV-Integer-", "HV-Integer+"}
);
inline constexpr auto kArchieRefreshNames = std::to_array<std::string_view>({"60Hz", "Variable"});
inline constexpr auto kArchieStereoNames = std::to_array<std::string_view>(
    {"0%", "25%", "50%", "100%"}
);
inline constexpr auto kArchieAudioFixNames = std::to_array<std::string_view>({"Disable", "Enable"});
inline constexpr auto kArchieYesNo = std::to_array<std::string_view>({"No", "Yes"});

inline constexpr proto::SubmenuNo kArchiePage{0};

[[nodiscard]] consteval proto::BitField archie_field(archie::ArchieOption o) {
    return archie::SystemCtrl::home_of(o).value().status;
}

inline constexpr auto kArchieOptionRows = std::to_array<OptionRow>({
    OptionRow::file(
        " Floppy 0: ",
        kArchiePage,
        archie::tag_of(archie::ArchieOption::Floppy0),
        {.slot = archie::ArchieCore::kFloppy0Slot,
         .browse_unmount = true,
         .recents = proto::FileRowId::mount(IoIndex{0}),
         .start = OptionRow::BrowseStart::Home}
    ),
    OptionRow::file(
        " Floppy 1: ",
        kArchiePage,
        archie::tag_of(archie::ArchieOption::Floppy1),
        {.slot = archie::ArchieCore::kFloppy1Slot,
         .browse_unmount = true,
         .recents = proto::FileRowId::mount(IoIndex{0}),
         .start = OptionRow::BrowseStart::Home}
    ),
    OptionRow::separator(kArchiePage),
    OptionRow::file(
        " HDD 0: ",
        kArchiePage,
        archie::tag_of(archie::ArchieOption::Hdd0),
        {.slot = archie::ArchieCore::kHdd0Slot,
         .browse_unmount = true,
         .recents = proto::FileRowId::mount(IoIndex{1}),
         .start = OptionRow::BrowseStart::Home}
    ),
    OptionRow::file(
        " HDD 1: ",
        kArchiePage,
        archie::tag_of(archie::ArchieOption::Hdd1),
        {.slot = archie::ArchieCore::kHdd1Slot,
         .browse_unmount = true,
         .recents = proto::FileRowId::mount(IoIndex{1}),
         .start = OptionRow::BrowseStart::Home}
    ),
    OptionRow::separator(kArchiePage),
    OptionRow::file(
        " OS ROM: ",
        kArchiePage,
        archie::tag_of(archie::ArchieOption::OsRom),
        {.slot = archie::ArchieCore::kRomSlot, .closes_on_pick = true}
    ),
    OptionRow::separator(kArchiePage),
    OptionRow::cycle(
        " Aspect Ratio:    ",
        kArchiePage,
        archie::tag_of(archie::ArchieOption::Aspect),
        {.bits = archie_field(archie::ArchieOption::Aspect), .values = kArchieAspectNames}
    ),
    OptionRow::cycle(
        " Scale:           ",
        kArchiePage,
        archie::tag_of(archie::ArchieOption::Scale),
        {.bits = archie_field(archie::ArchieOption::Scale), .values = kArchieScaleNames}
    ),
    OptionRow::cycle(
        " Refresh Rate:    ",
        kArchiePage,
        archie::tag_of(archie::ArchieOption::Refresh),
        {.bits = archie_field(archie::ArchieOption::Refresh), .values = kArchieRefreshNames}
    ),
    OptionRow::cycle(
        " Stereo Mix:      ",
        kArchiePage,
        archie::tag_of(archie::ArchieOption::StereoMix),
        {.bits = archie_field(archie::ArchieOption::StereoMix), .values = kArchieStereoNames}
    ),
    OptionRow::cycle(
        " 25MHz Audio Fix: ",
        kArchiePage,
        archie::tag_of(archie::ArchieOption::AudioFix),
        {.bits = archie_field(archie::ArchieOption::AudioFix), .values = kArchieAudioFixNames}
    ),
    OptionRow::host_fact(
        " Swap Joysticks:  ",
        kArchiePage,
        archie::tag_of(archie::ArchieOption::JoySwap),
        {.host = OptionRow::Host::JoySwap, .values = kArchieYesNo, .steps = true}
    ),
    OptionRow::cycle(
        " Swap Btn 2/3:    ",
        kArchiePage,
        archie::tag_of(archie::ArchieOption::ButtonSwap),
        {.values = kArchieYesNo}
    ),
});

inline constexpr auto kArchieOptionPages = std::to_array<std::string_view>({""});

inline constexpr auto kArchiePolls = std::to_array<proto::user_io::PollShape>({
    proto::user_io::PollShape::ChangeCounter,
    proto::user_io::PollShape::KbdController,
});

inline constexpr auto kArchieDiskFormats = std::to_array<svc::DiskFormatRow>({
    {.ext = {},
     .size_bytes = 0,
     .tolerance = 0,
     .magic = {},
     .codec = svc::DiskCodec::Raw,
     .why = "ide.cpp:1115-1164 ide_open: the image opens raw, read-write when allowed"},
});

inline constexpr auto kArchieIdeChannels = std::to_array<ide::IdeChannelRow>({
    {.base = ide::kIdeChannel0Base,
     .request = ide::kIdeChannel0Request,
     .task_file_at = ide::kOneChannelTaskFileAt,
     .units = {.master = archie::ArchieCore::kHdd0Unit, .slave = archie::ArchieCore::kHdd1Unit},
     .mounts = ide::MountRule::EveryNameDisk,
     .arms = ide::ArmRule::NextReset},
});
inline constexpr ide::IdeBus kArchieIdeBus{
    .channels = kArchieIdeChannels,
    .geometry = ide::kHeaderGeometry
};

std::unique_ptr<IDiskServant> make_archie_ide(const CoreProfile& p, const ServantGrant& g);
inline constexpr auto kArchieDiskServants = std::to_array<DiskServantRow>({
    {.protocol = proto::DiskProtocol::Ide, .make = &make_archie_ide},
});

inline constexpr CoreProfile kArchie{
    .kind = CoreKind::Archie,
    .name = "ARCHIE",
    .rbf = "Archie",
    .services = kArchieServices,
    .slots = kArchieSlots,
    .boot_assets = {},
    .start = StartRule::None,
    .signatures = {},
    .suppresses_mgl = true,
    .disk_formats = kArchieDiskFormats,
    .option_rows = kArchieOptionRows,
    .option_pages = kArchieOptionPages,

    .no_stream_role = true,

    .reset = {.ladders = true, .restore_boots = true, .reload_hold = std::chrono::seconds{1}},
    .host =
        {.forces_gui_f12 = true,
         .input_sink = InputSinkId::KbdController,
         .keys = {.num_lock_own = true}},

    .config_codec = infra::OptRef<const IConfigCodec>{archie::kArchieConfigCodec},
    .settings_in_startup_slot = true,

    .grants = {Grant::Disk},
    .polls = kArchiePolls,
    .cmos = infra::OptRef<const CmosLayout>{archie::ArchieCore::kCmos},
};

std::unique_ptr<Core> make_archie(const CoreProfile& p, const CoreGrant& g);

std::unique_ptr<BootLadder> make_archie_ladder(const CoreProfile& p, const LadderContext& ctx);

}
