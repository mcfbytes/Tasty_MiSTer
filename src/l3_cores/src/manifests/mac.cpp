// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/manifests/mac.h"

#include <span>

#include "cores/generic_profile.h"
#include "cores/mac/blue_scsi_changer.h"
#include "cores/mac/blue_scsi_toolbox.h"
#include "cores/mac/mac_cd_drive.h"
#include "cores/mac/mac_cd_image.h"
#include "cores/mac/mac_core.h"
#include "cores/mac/toolbox_slot.h"
#include "proto/types.h"

namespace mister::cores::manifests {

static_assert(mac::kToolboxSlot == proto::SlotIndex{3});
static_assert(mac::kCdSlot == proto::SlotIndex{4});
static_assert(mac::kChangerSlot == proto::SlotIndex{5});

static_assert(mac::kCdAudioLba == proto::Lba{0x40000000u});
static_assert(mac::kCdCommandLba == proto::Lba{0x7C000000u});
static_assert(mac::kCdTocLba == proto::Lba{0x7FFF0000u});
static_assert(mac::kCdToc.blocks == proto::BlockCount{2});
static_assert(
    mac::kCdAudio.end() == mac::kCdCommandLba,
    "the audio window stops where the command windows start"
);

static_assert(
    mac::kCdFrameLba == proto::Lba{0x7C000000u}
    && mac::kCdOrderLba == proto::Lba{0x7D000000u}
    && mac::kCdReplyLba == mac::kCdOrderLba + mac::kCdAskBlocks
    && mac::kCdReplyLba + mac::kCdAskBlocks <= mac::kCdTocLba
);
static_assert(mac::kCdCommand.end() == mac::kCdTocLba);

static_assert(mac::kCdAudio.block_size == proto::BlockSize{2352});
static_assert(
    kMacLc.block_sector_floor.is_sector(2352)
    && kMacPlus.block_sector_floor.is_sector(2352)
    && kMacQuadra800.block_sector_floor.is_sector(2352)
    && kMacPpc7300.block_sector_floor.is_sector(2352)
);

static_assert(mac::kBlueScsiTailBlocks == 128);
static_assert(mac::kToolboxRpc.end() == proto::Lba{129});

static_assert(mac::kCdData.end_byte() <= mac::kCdCommand.first_byte());
static_assert(mac::kCdCommand.end_byte() <= mac::kCdToc.first_byte());
static_assert(mac::kCdToc.end_byte() <= mac::kCdAudio.first_byte());
static_assert(proto::lba_windows_joined(kMacLc.lba_windows));

consteval bool has_a_command_window(const CoreProfile& p) {
    for (const proto::LbaWindowRow& w : p.lba_windows)
        if (w.policy == proto::WindowPolicy::Live)
            return true;
    return false;
}

static_assert(has_a_command_window(kMacQuadra800) && has_a_command_window(kMacPpc7300));
static_assert(!has_a_command_window(kMacLc) && !has_a_command_window(kMacPlus));

static_assert(kMacRepulse.after == std::chrono::milliseconds{60000});
static_assert(kMacRepulse.slot == mac::kCdSlot);

static_assert(kMacControlSlots[0].slot != kMacControlSlots[1].slot);
static_assert(kMacLc.undeclared_role == SlotRole::Save);

static_assert(
    kMacLc.slots.size() == 2
    && kMacLc.slots[0].index == IoIndex{8}
    && kMacLc.slots[1].index == IoIndex{9}
    && kMacLc.slots[0].role == SlotRole::Drive
    && kMacLc.slots[1].role == SlotRole::Drive
);

consteval bool holds_the_cd_slot_alone(
    const CoreProfile& p,
    std::span<const SlotServantRow> servants
) {
    for (const proto::LbaWindowRow& w : p.lba_windows)
        if (w.slot != mac::kCdSlot)
            return false;
    for (const SlotServantRow& s : servants)
        if (s.slot != mac::kCdSlot)
            return false;
    return p.control_slots.empty();
}

static_assert(holds_the_cd_slot_alone(kMacPlus, kMacCdSlotServants));

consteval bool mounts_as_a_rowless_core(const CoreProfile& p) {
    return p.start == kGenericProfile.start
        && p.undeclared_role == kGenericProfile.undeclared_role
        && p.undeclared_start_mount == kGenericProfile.undeclared_start_mount
        && p.disk_formats.data() == kGenericProfile.disk_formats.data()
        && p.slots.empty()
        && p.boot_assets.empty()
        && p.start_assets.empty()
        && p.services.empty()
        && p.grants.none()
        && p.lba_windows.empty()
        && p.default_image_ext.empty();
}

static_assert(mounts_as_a_rowless_core(kLbMacTwo));

static_assert(
    kMacLc.rtc_zone == os::ZoneReading::InForce
    && kMacPlus.rtc_zone == os::ZoneReading::InForce
    && kMacQuadra800.rtc_zone == os::ZoneReading::InForce
    && kMacPpc7300.rtc_zone == os::ZoneReading::InForce
);

std::unique_ptr<Core> make_mac(const CoreProfile& p, const CoreGrant& g) {
    return std::make_unique<mac::MacCore>(p, g);
}

std::unique_ptr<svc::IStorageBackend> make_mac_toolbox(const SlotServantTerms& t) {
    return std::make_unique<mac::ToolboxSlot<mac::BlueScsiToolbox>>(t.vfs, mac::BlueScsiToolbox{});
}

std::unique_ptr<svc::IStorageBackend> make_mac_cd(const SlotServantTerms& t) {
    return std::make_unique<mac::MacCdImage>(t.vfs, t.mount_reads);
}

std::unique_ptr<svc::IStorageBackend> make_mac_cd_drive(const SlotServantTerms& t) {
    return std::make_unique<mac::MacCdDrive>(t.vfs, t.mount_reads);
}

std::unique_ptr<svc::IStorageBackend> make_mac_changer(const SlotServantTerms& t) {
    return std::make_unique<mac::ToolboxSlot<mac::BlueScsiChanger>>(
        t.vfs,
        mac::BlueScsiChanger{mac::kCdSlot, t.remount}
    );
}

}
