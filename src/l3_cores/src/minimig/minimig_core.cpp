// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/minimig/minimig_core.h"

#include <cstring>
#include <utility>

#include "cores/core_adopt.h"
#include "cores/fact_files.h"
#include "cores/ide/ide_poll.h"
#include "cores/minimig/cd_decl.h"
#include "cores/minimig/floppy_poll.h"
#include "cores/minimig/minimig_cd_units.h"
#include "cores/minimig/minimig_fact.h"
#include "cores/minimig/minimig_hard_disks.h"
#include "cores/mounted_path.h"
#include "infra/byte_view.h"
#include "infra/indexed_span.h"
#include "infra/path_parts.h"
#include "proto/disk_notice.h"
#include "proto/disk_protocol.h"
#include "proto/link/link.h"
#include "proto/link/poll_frame_read.h"
#include "proto/link/wire.h"
#include "proto/uio_opcodes.h"

namespace mister::cores::minimig {

namespace {

constexpr std::string_view kNoDisk = "* no disk *";
constexpr std::string_view kAfterReset = "* active after reset *";
constexpr std::string_view kCountHint = " KP +/- to add/remove drives";

constexpr std::size_t kWholeNameChars = 22;
constexpr std::size_t kCutNameChars = 21;
constexpr std::string_view kPadlock = " \x17";

}

Ex<void> MinimigCore::do_adopt(proto::link::Wire& wire, const CoreAdopt&) {
    TASTY_SEAT_BODY(MinimigCore);
    if (!floppy_port_() || !ide_port_() || !cd_port_())
        return std::unexpected(Error{Errc::not_found, ERR_SITE(), 0});
    options_.set_cd_hardware(probe_cd_hardware_(wire.port()));
    return {};
}

bool MinimigCore::probe_cd_hardware_(hal::ISpiTransport& port) const noexcept {
    proto::link::Link link{port};
    const Ex<hal::LinkWord> reply = link.command(proto::UioOp::GetVmode);
    return reply && *reply == hal::LinkWord{1};
}

infra::OptRef<IDiskPort> MinimigCore::floppy_port_() noexcept {
    return host().disk[proto::DiskProtocol::AmigaFloppy];
}

infra::OptRef<IDiskPort> MinimigCore::ide_port_() noexcept {
    return host().disk[proto::DiskProtocol::Ide];
}

infra::OptRef<IDiskPort> MinimigCore::cd_port_() noexcept {
    return host().disk[proto::DiskProtocol::AmigaCd];
}

void MinimigCore::service_kick(proto::link::Wire& wire) noexcept {
    TASTY_SEAT_BODY(MinimigCore);
    proto::link::Link link{wire.port()};
    if (const auto port = floppy_port_())
        port->service_rt(link, kFloppyPoll);
    if (const auto port = ide_port_())
        port->service_rt(link, ide_music_ ? ide::kTwoChannelIdeCddaPoll : ide::kTwoChannelIdePoll);
    if (const auto port = cd_port_())
        port->service_rt(link, cd_decl::kCdPoll);
}

MountState MinimigCore::mount_slot(
    proto::link::Wire&,
    proto::SlotIndex slot,
    std::string_view path
) {
    TASTY_SEAT_BODY(MinimigCore);
    const std::optional<proto::DiskUnit> drive = floppy_of_(slot);
    const infra::OptRef<IDiskPort> port = floppy_port_();
    if (!drive || !port)
        return MountState::Failed;

    if (configured_drives_() == DriveCount{} && !path.empty())
        return MountState::Done;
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
    b.read_only = b.bound && port->bound_read_only(unit);
    return answer;
}

std::optional<proto::DiskUnit> MinimigCore::floppy_of_(proto::SlotIndex slot) noexcept {

    if (!slot.below<kFloppyDrives>())
        return std::nullopt;
    return proto::DiskUnit::of(slot);
}

std::optional<proto::DiskUnit> MinimigCore::floppy_row_(proto::OptionRowIndex row) const noexcept {
    const infra::IndexedSpan<const OptionRow, proto::OptionRowIndex> rows{profile().option_rows};
    const auto found = rows.find(row);
    const OptionRow::FileArm* const file = found ? found->file_arm() : nullptr;
    if (file == nullptr || !file->counted)
        return std::nullopt;
    return floppy_of_(file->slot.block_slot());
}

OptionRowView MinimigCore::option_view(proto::OptionRowIndex row) noexcept {
    TASTY_SEAT_BODY(MinimigCore);
    if (const std::optional<proto::DiskUnit> unit = floppy_row_(row))
        return floppy_view_(*unit);
    return options_.view(row, cfg_);
}

Ex<void> MinimigCore::set_option(
    proto::link::Wire& wire,
    proto::OptionRowIndex row,
    proto::FieldValue choice
) {
    TASTY_SEAT_BODY(MinimigCore);
    if (floppy_row_(row)) {
        const std::optional<DriveAct> act = drive_act_at(choice);
        if (!act)
            return std::unexpected(row.refusal(Errc::slot_range, ERR_SITE()));
        return count_floppies_(wire, *act);
    }
    const proto::DriveSpeed was = cfg_.ext_cfg().cd_speed();
    Ex<void> done = options_.set(row, choice, cfg_, {frames_, wire});
    if (cfg_.ext_cfg().cd_speed() != was)
        order_cd_speed_();
    if (const auto record = options_.cd_switch(row); done && record)
        if (const std::optional<CdDriveRow> drive = cd_drive_of(*record))
            bind_cd_drive_(*drive);
    return done;
}

DriveCount MinimigCore::configured_drives_() const noexcept {
    const DriveCount saved = cfg_.floppy_drives();
    if (saved == DriveCount{} && takes_none_ == ZeroDrives::Unsupported)
        return DriveCount{1};
    return saved;
}

OptionRowView MinimigCore::floppy_view_(proto::DiskUnit unit) noexcept {
    const DriveCount configured = configured_drives_();
    const bool runs = running_.holds(unit);
    const FloppyBind& b = floppies_[unit];

    const bool hints_at_none = configured == DriveCount{} && configured.ends_at(unit);
    OptionRowView view{
        .current = runs && b.bound ? std::uint8_t{1} : std::uint8_t{0},
        .dimmed = !runs || !configured.holds(unit),
        .skipped = !runs && !hints_at_none
    };
    if (configured.ends_at(unit)) {
        view.text = kCountHint;
        view.bare = true;
    } else if (runs && b.bound) {
        const std::string_view name = infra::basename(b.path.view());
        (void)floppy_text_.assign(
            name.size() > kWholeNameChars ? name.substr(0, kCutNameChars) : name
        );
        if (b.read_only)
            (void)floppy_text_.append(kPadlock);
        view.text = floppy_text_.view();
    } else if (runs) {
        view.text = kNoDisk;
    } else if (configured.holds(unit)) {
        view.text = kAfterReset;
    } else {
        view.bare = true;
    }
    return view;
}

Ex<void> MinimigCore::count_floppies_(proto::link::Wire& wire, DriveAct act) {
    if (act == DriveAct::EjectAll) {
        running_.each([this](proto::DiskUnit unit) { eject_floppy_(unit); });
        return {};
    }
    const DriveCount was = configured_drives_();
    const DriveCount next = act == DriveAct::Add ? was.more() : was.fewer(takes_none_);
    if (next == was)
        return {};
    return options_.apply_drives(next, cfg_, {frames_, wire});
}

RowsMoved MinimigCore::read_running_drives_(hal::ISpiTransport& port) noexcept {
    proto::link::Link link{port};
    const proto::link::PollFrameRead read = link.read_poll_frame(kFloppyRequestFrame, std::nullopt);
    if (read.outcome != proto::link::PollFrameRead::Outcome::Taken)
        return RowsMoved::No;
    const hal::LinkWord request = read.frame.replies[kFloppyRequestReply];
    const DriveCount now = DriveCount::of_request(request);
    const ZeroDrives takes = DriveCount::zero_support(request);
    const bool count_moved = std::exchange(running_, now) != now;
    const bool takes_moved = std::exchange(takes_none_, takes) != takes;
    return count_moved || takes_moved ? RowsMoved::Yes : RowsMoved::No;
}

Ex<RowsMoved> MinimigCore::on_apply_load_facts(
    proto::link::Wire& wire,
    std::span<const std::uint8_t> facts,
    const FactFiles&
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

                if (read_running_drives_(wire.port()) == RowsMoved::Yes)
                    moved = RowsMoved::Yes;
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
            case MinimigFact::DriveSoundsLoaded:
                options_.set_drive_sounds(DriveSounds::Loaded);
                moved = RowsMoved::Yes;
                break;
            case MinimigFact::kCount:
                return std::unexpected(Error{Errc::bad_format, ERR_SITE(), fact});
        }
    }
    return moved;
}

void MinimigCore::detach_floppies_() noexcept {
    DriveCount{kFloppyDrives}.each([this](proto::DiskUnit unit) { eject_floppy_(unit); });
}

void MinimigCore::eject_floppy_(proto::DiskUnit unit) noexcept {
    floppies_[unit] = FloppyBind{};
    const infra::OptRef<IDiskPort> port = floppy_port_();
    if (!port)
        return;
    port->abandon_command_on(unit);
    port->order_bind(unit, {});
}

void MinimigCore::bind_hard_disks_() noexcept {
    const infra::OptRef<IDiskPort> port = ide_port_();
    if (!port)
        return;
    trays_ = {};
    ide_music_ = false;
    for (const HardDisk& disk : kHardDisks) {
        if (!cfg_.unit_enabled(disk.drive))
            continue;
        const std::string_view image = cfg_.drive_image(disk.drive);
        const bool tray = cfg_.unit_mode(disk.drive) == MinimigConfig::UnitMode::Removable;
        if (tray)
            trays_ = trays_.with(disk.unit);
        if (tray || (!image.empty() && !hard_disk_name(image)))
            ide_music_ = true;
    }
    port->order_trays(trays_);
    port->order_notice(proto::DiskNotice::Reset);
    for (const HardDisk& disk : kHardDisks)
        bind_hard_disk_(disk);
}

void MinimigCore::bind_hard_disk_(const HardDisk& disk) noexcept {
    if (const infra::OptRef<IDiskPort> port = ide_port_())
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

Ex<RowsMoved> MinimigCore::on_osd_opened(proto::link::Wire& wire) {
    TASTY_SEAT_BODY(MinimigCore);
    if (const auto port = cd_port_())
        port->order_notice(proto::DiskNotice::OsdShown);
    return read_running_drives_(wire.port());
}

Ex<void> MinimigCore::apply(proto::link::Wire&, ConfigBlob value) {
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

Ex<void> MinimigCore::on_mount(proto::link::Wire&, proto::IoIndex slot, const MountedPath& image) {
    TASTY_SEAT_BODY(MinimigCore);
    if (slot == kKickstartSlot) {
        cfg_.set_kickstart(image.path);
    } else if (slot == kExtRomSlot) {
        cfg_.set_ext_rom(image.path);
    } else if (const std::optional<HardDisk> disk = hard_disk_on(slot)) {

        cfg_.set_drive_image(disk->drive, image.path);
        if (trays_.contains(disk->unit))
            bind_hard_disk_(*disk);
    } else if (const std::optional<CdDriveRow> cd = cd_drive_on(slot)) {

        cfg_.set_drive_image(cd->drive, image.path);
        bind_cd_drive_(*cd);
    } else {

        return std::unexpected(slot.refusal(Errc::slot_range, ERR_SITE()));
    }
    return {};
}

}
