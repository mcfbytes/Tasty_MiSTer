// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/minimig/minimig_core.h"

#include <cstring>

#include "cores/core_adopt.h"
#include "cores/ide/ide_poll.h"
#include "cores/minimig/cd_decl.h"
#include "cores/minimig/floppy_poll.h"
#include "cores/minimig/minimig_cd_units.h"
#include "cores/minimig/minimig_fact.h"
#include "cores/minimig/minimig_hard_disks.h"
#include "cores/mounted_path.h"
#include "infra/byte_view.h"
#include "proto/disk_notice.h"
#include "proto/disk_protocol.h"
#include "proto/link/link.h"
#include "proto/uio_opcodes.h"

namespace mister::cores::minimig {

Ex<void> MinimigCore::do_adopt(const CoreAdopt&) {
    TASTY_SEAT_BODY(MinimigCore);
    if (!floppy_port_() || !ide_port_() || !cd_port_())
        return std::unexpected(Error{Errc::not_found, ERR_SITE(), 0});
    options_.set_cd_hardware(probe_cd_hardware_());
    return {};
}

bool MinimigCore::probe_cd_hardware_() const noexcept {
    proto::link::Link link{host().link};
    const Ex<hal::LinkWord> reply = link.command(proto::UioOp::GetVmode);
    return reply && *reply == hal::LinkWord{1};
}

infra::OptRef<IDiskPort> MinimigCore::floppy_port_() const noexcept {
    return host().disk[proto::DiskProtocol::AmigaFloppy];
}

infra::OptRef<IDiskPort> MinimigCore::ide_port_() const noexcept {
    return host().disk[proto::DiskProtocol::Ide];
}

infra::OptRef<IDiskPort> MinimigCore::cd_port_() const noexcept {
    return host().disk[proto::DiskProtocol::AmigaCd];
}

void MinimigCore::service_kick() noexcept {
    TASTY_SEAT_BODY(MinimigCore);
    proto::link::Link link{host().link};
    if (const auto port = floppy_port_())
        port->service_rt(link, kFloppyPoll);
    if (const auto port = ide_port_())
        port->service_rt(link, ide::kTwoChannelIdePoll);
    if (const auto port = cd_port_())
        port->service_rt(link, cd_decl::kCdPoll);
}

MountState MinimigCore::mount_slot(proto::SlotIndex slot, std::string_view path) {
    TASTY_SEAT_BODY(MinimigCore);
    const std::optional<proto::DiskUnit> drive = floppy_of_(slot);
    const infra::OptRef<IDiskPort> port = floppy_port_();
    if (!drive || !port)
        return MountState::Failed;
    const proto::DiskUnit unit = *drive;
    const auto found = floppies_.find(unit);
    if (!found)
        return MountState::Failed;
    FloppyBind& b = *found;
    if (!b.out || b.path.view() != path) {
        (void)b.path.assign(path);
        b.out = true;
        b.bound = false;
        port->order_bind(unit, path);
    }
    const MountState answer = port->bind_answer(unit);
    if (answer == MountState::Pending)
        return MountState::Pending;
    b.out = false;
    b.bound = answer == MountState::Done && !path.empty();
    return answer;
}

std::optional<proto::DiskUnit> MinimigCore::floppy_of_(proto::SlotIndex slot) noexcept {

    if (!slot.below<kFloppyDrives>())
        return std::nullopt;
    return proto::DiskUnit::of(slot);
}

bool MinimigCore::floppy_bound(proto::DiskUnit unit) const noexcept {
    const auto found = floppies_.find(unit);
    return found && found->bound;
}

Ex<RowsMoved> MinimigCore::on_apply_load_facts(
    std::span<const std::uint8_t> facts,
    std::string_view
) {
    TASTY_SEAT_BODY(MinimigCore);
    RowsMoved moved = RowsMoved::No;
    for (const std::uint8_t fact : facts) {
        switch (fact_of(fact)) {
            case MinimigFact::DetachFloppies:
                detach_floppies_();
                break;
            case MinimigFact::BindHardDisks:
                bind_hard_disks_();
                break;
            case MinimigFact::ForceNtsc:
                cfg_.set_ntsc(true);
                moved = RowsMoved::Yes;
                break;
            case MinimigFact::ForcePal:
                cfg_.set_ntsc(false);
                moved = RowsMoved::Yes;
                break;
            case MinimigFact::BindCdDrives:
                bind_cd_drives_();
                break;
            case MinimigFact::CdReset:
                if (const auto port = cd_port_())
                    port->order_notice(proto::DiskNotice::Reset);
                break;
            case MinimigFact::PresetCd32Whole:
                apply_start_preset_(MinimigConfig::Preset::Cd32, MinimigConfig::kWholeKickstart);
                moved = RowsMoved::Yes;
                break;
            case MinimigFact::PresetCd32Split:
                apply_start_preset_(MinimigConfig::Preset::Cd32, proto::FileSize{});
                moved = RowsMoved::Yes;
                break;
            case MinimigFact::PresetCdtvWhole:
                apply_start_preset_(MinimigConfig::Preset::Cdtv, MinimigConfig::kWholeKickstart);
                moved = RowsMoved::Yes;
                break;
            case MinimigFact::PresetCdtvSplit:
                apply_start_preset_(MinimigConfig::Preset::Cdtv, proto::FileSize{});
                moved = RowsMoved::Yes;
                break;
            case MinimigFact::kCount:
                return std::unexpected(Error{Errc::bad_format, ERR_SITE(), fact});
        }
    }
    return moved;
}

void MinimigCore::detach_floppies_() noexcept {
    const infra::OptRef<IDiskPort> port = floppy_port_();
    for (std::uint8_t u = 0; u < kFloppyDrives; ++u) {
        const proto::DiskUnit unit{u};
        floppies_[unit] = FloppyBind{};
        if (!port)
            continue;
        port->abandon_command_on(unit);
        port->order_bind(unit, {});
    }
}

void MinimigCore::bind_hard_disks_() noexcept {
    const infra::OptRef<IDiskPort> port = ide_port_();
    if (!port)
        return;
    for (const HardDisk& disk : kHardDisks)
        port->order_bind(
            disk.unit,
            cfg_.unit_enabled(disk.drive) ? cfg_.drive_image(disk.drive) : std::string_view{}
        );
}

void MinimigCore::bind_cd_drives_() noexcept {
    order_cd_speed_();
    for (const CdDriveRow& drive : kCdDrives)
        bind_cd_drive_(drive);
}

void MinimigCore::order_cd_speed_() noexcept {
    if (const auto port = cd_port_())
        port->order_speed(cfg_.ext_cfg().cd_speed());
}

void MinimigCore::bind_cd_drive_(const CdDriveRow& drive) noexcept {
    const infra::OptRef<IDiskPort> port = cd_port_();
    if (!port)
        return;
    port->order_bind(
        drive.unit,
        cfg_.unit_mode(drive.drive) != MinimigConfig::UnitMode::Off ? cfg_.drive_image(drive.drive)
                                                                    : std::string_view{}
    );
}

void MinimigCore::apply_start_preset_(
    MinimigConfig::Preset preset,
    proto::FileSize kickstart
) noexcept {
    cfg_.apply(preset, kickstart);
    bind_cd_drives_();
}

Ex<void> MinimigCore::on_osd_opened() {
    TASTY_SEAT_BODY(MinimigCore);
    if (const auto port = cd_port_())
        port->order_notice(proto::DiskNotice::OsdShown);
    return {};
}

Ex<void> MinimigCore::apply(ConfigBlob value) {
    TASTY_SEAT_BODY(MinimigCore);
    if (value.bytes.empty()) {
        cfg_ = MinimigConfig::defaults();
        return {};
    }
    if (value.bytes.size() != cfg_.image.size()) {
        return std::unexpected(
            proto::FileSize::of(value.bytes).refusal(Errc::bad_format, ERR_SITE())
        );
    }
    std::memcpy(cfg_.image.data(), value.bytes.data(), cfg_.image.size());
    return {};
}

std::span<const std::byte> MinimigCore::value(std::span<std::byte> dst) const noexcept {
    TASTY_SEAT_BODY(MinimigCore);
    if (dst.size() < cfg_.image.size())
        return {};
    std::memcpy(dst.data(), cfg_.image.data(), cfg_.image.size());
    return dst.first(cfg_.image.size());
}

Ex<void> MinimigCore::on_mount(proto::IoIndex slot, const MountedPath& image) {
    TASTY_SEAT_BODY(MinimigCore);
    if (slot == kKickstartSlot) {
        cfg_.set_kickstart(image.path);
    } else if (slot == kExtRomSlot) {
        cfg_.set_ext_rom(image.path);
    } else if (const std::optional<HardDisk> disk = hard_disk_on(slot)) {

        cfg_.set_drive_image(disk->drive, image.path);
    } else if (const std::optional<CdDriveRow> cd = cd_drive_on(slot)) {

        cfg_.set_drive_image(cd->drive, image.path);
        bind_cd_drive_(*cd);
    } else {

        return std::unexpected(slot.refusal(Errc::slot_range, ERR_SITE()));
    }
    return {};
}

}
