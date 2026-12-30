// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/manifests/mac.h"

#include "cores/generic_profile.h"
#include "cores/mac/blue_scsi_changer.h"
#include "cores/mac/blue_scsi_toolbox.h"
#include "cores/mac/mac_cd_image.h"
#include "cores/mac/mac_core.h"
#include "cores/mac/toolbox_slot.h"
#include "proto/types.h"

namespace mister::cores::manifests {

static_assert(mac::kToolboxSlot == proto::SlotIndex{3});
static_assert(mac::kCdSlot == proto::SlotIndex{4});
static_assert(mac::kChangerSlot == proto::SlotIndex{5});

static_assert(mac::kCdAudioLba == proto::Lba{0x40000000u});
static_assert(mac::kCdTocLba == proto::Lba{0x7FFF0000u});
static_assert(mac::kCdToc.blocks == proto::BlockCount{2});
static_assert(mac::kCdAudio.end() == mac::kCdTocLba, "the audio window runs up to the TOC block");

static_assert(mac::kCdAudio.block_size == proto::BlockSize{2352});
static_assert(kMacLc.block_sector_floor.is_sector(2352));

static_assert(mac::kBlueScsiTailBlocks == 128);
static_assert(mac::kToolboxRpc.end() == proto::Lba{129});

static_assert(mac::kCdData.end_byte() <= mac::kCdToc.first_byte());
static_assert(mac::kCdToc.end_byte() <= mac::kCdAudio.first_byte());
static_assert(lba_windows_joined(kMacLc.lba_windows));

static_assert(kMacLc.repulse.after == std::chrono::milliseconds{60000});
static_assert(kMacLc.repulse.slot == mac::kCdSlot);

static_assert(kMacLcControlSlots[0].slot != kMacLcControlSlots[1].slot);
static_assert(kMacLc.undeclared_role == SlotRole::Save);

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
        && p.lba_windows.empty();
}

static_assert(
    mounts_as_a_rowless_core(kMacPlus)
    && mounts_as_a_rowless_core(kMacQuadra800)
    && mounts_as_a_rowless_core(kLbMacTwo)
);

static_assert(
    kMacLc.rtc_zone == os::ZoneReading::InForce
    && kMacPlus.rtc_zone == os::ZoneReading::InForce
    && kMacQuadra800.rtc_zone == os::ZoneReading::InForce
);

std::unique_ptr<Core> make_maclc(const CoreProfile& p, const CoreGrant& g) {
    return std::make_unique<mac::MacCore>(p, g);
}

std::unique_ptr<svc::IStorageBackend> make_maclc_toolbox(const SlotServantTerms& t) {
    return std::make_unique<mac::ToolboxSlot<mac::BlueScsiToolbox>>(t.vfs, mac::BlueScsiToolbox{});
}

std::unique_ptr<svc::IStorageBackend> make_maclc_cd(const SlotServantTerms& t) {
    return std::make_unique<mac::MacCdImage>(t.vfs, t.mount_reads);
}

std::unique_ptr<svc::IStorageBackend> make_maclc_changer(const SlotServantTerms& t) {
    return std::make_unique<mac::ToolboxSlot<mac::BlueScsiChanger>>(
        t.vfs,
        mac::BlueScsiChanger{mac::kCdSlot, t.remount}
    );
}

}
