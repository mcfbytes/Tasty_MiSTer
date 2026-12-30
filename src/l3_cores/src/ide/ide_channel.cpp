// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/ide/ide_channel.h"

#include <array>
#include <memory>
#include <span>
#include <utility>

#include "cores/ide/atapi_disc.h"
#include "cores/ide/ide_act_wire.h"
#include "cores/ide/ide_engine.h"
#include "infra/ascii.h"
#include "infra/byte_view.h"
#include "infra/path_parts.h"
#include "infra/prelude.h"
#include "svc/disk_image.h"
#include "svc/file.h"
#include "svc/rdb_blocks.h"
#include "svc/rdb_virtual_image.h"
#include "svc/read_bounded.h"
#include "svc/vfs.h"

namespace mister::cores::ide {

namespace {

constexpr std::array<IdeDriveSelect, 2> kDrives{IdeDriveSelect::Master, IdeDriveSelect::Slave};
constexpr std::string_view kVhdExtension = ".vhd";
constexpr std::string_view kHdfExtension = ".hdf";

[[nodiscard]] constexpr bool named_by(std::string_view path, std::string_view extension) noexcept {
    return path.size() > extension.size() && infra::iends_with(path, extension);
}

[[nodiscard]] constexpr bool disk_name(std::string_view path, MountRule mounts) noexcept {
    return named_by(path, kVhdExtension)
        || (mounts == MountRule::DiscElseDisk && named_by(path, kHdfExtension));
}

}

IdeChannel::IdeChannel(
    const IdeChannelRow& row,
    infra::OptRef<const svc::Vfs> vfs,
    std::span<const svc::DiskFormatRow> formats,
    const IGeometryRule& geometry
) noexcept
    : row_(row),
      vfs_(vfs),
      formats_(formats),
      geometry_(geometry),
      engine_(row.reset_diagnostic),
      wire_(row) {
    if (vfs_)
        card_.emplace(*vfs_);
}

void IdeChannel::configure(IdeDriveSelect drive, std::string_view path) noexcept {
    TASTY_SEAT_BODY(IdeChannel);

    if (open_)
        cut_();
    if (!units_.at(drive).configured.assign(path))
        units_.at(drive).configured.clear();

    if (hot_swap_allowed_(drive) && units_.at(drive).tray != Tray::Fixed) {
        hot_mount_(drive);
        return;
    }

    if (row_.arms == ArmRule::NextReset || !presented_ || last_ == IdeRequest::Reset)
        units_.at(drive).armed = true;
}

void IdeChannel::set_trays(DrivePair<bool> removable) noexcept {
    TASTY_SEAT_BODY(IdeChannel);
    for (const IdeDriveSelect drive : kDrives) {
        UnitState& unit = units_.at(drive);
        const bool was = std::exchange(unit.removable, removable.at(drive));
        if (!was && !unit.removable)
            continue;
        unit.allow = false;
        unit.tray = Tray::Fixed;
        unit.mounted.clear();
        unit.armed = true;
    }
}

void IdeChannel::cut_() noexcept {
    open_ = false;
    if (!wire_.moves_data())
        return;
    wire_.clear();
    engine_.cut();
}

std::optional<IdeRequest> IdeChannel::asks(const proto::user_io::PollFrame& block) const noexcept {
    return ide_request_of(block.reply(proto::ReplyIndex{}), row_.request);
}

std::optional<svc::VhdSidecar> IdeChannel::sidecar_of_(std::string_view path) const noexcept {
    if (!vfs_)
        return std::nullopt;
    const std::optional<infra::PathText> sidecar_path = svc::vhd_sidecar_path(path);
    if (!sidecar_path)
        return std::nullopt;
    auto file = vfs_->open(sidecar_path->view(), svc::OpenMode::ReadWhole);
    if (!file)
        return std::nullopt;
    const auto text = svc::read_bounded(**file, kSidecarBytes);
    if (!text)
        return std::nullopt;
    const auto parsed = svc::parse_vhd_sidecar(infra::as_text(std::span{*text}));
    if (!parsed)
        return std::nullopt;
    return *parsed;
}

void IdeChannel::mount_(IdeDriveSelect drive, MountWhen when) noexcept {
    TASTY_SEAT_BODY(IdeChannel);
    const std::string_view path = units_.at(drive).configured.view();
    const bool hot_unit = hot_swap_allowed_(drive) && units_.at(drive).tray != Tray::Fixed;
    if (path.empty()) {
        serve_empty_(drive);
        return;
    }
    if (disk_name(path, row_.mounts)) {

        if (hot_unit) {
            refused_mounts_.add();
            serve_empty_(drive);
            return;
        }
        mount_disk_(drive);
        return;
    }
    switch (row_.mounts) {
        case MountRule::DiskOnly:
            refused_mounts_.add();
            engine_.eject(drive, wire_);
            units_.at(drive).tray = Tray::Fixed;
            units_.at(drive).mounted = units_.at(drive).configured;
            return;
        case MountRule::DiscElseAbsent:
            mount_disc_(drive, when);
            return;
        case MountRule::EveryNameDisk:
            mount_disk_(drive);
            return;
        case MountRule::DiscElseDisk:
            mount_disc_or_disk_(drive, when);
            return;
    }
}

void IdeChannel::serve_empty_(IdeDriveSelect drive) noexcept {
    if (empty_tray_(drive) == Tray::Empty) {

        engine_.insert_disc(drive, IdeEngine::DiscMount{}, wire_);
        units_.at(drive).tray = Tray::Empty;
    } else {
        engine_.eject(drive, wire_);
        units_.at(drive).tray = Tray::Fixed;
    }
    units_.at(drive).mounted = units_.at(drive).configured;
}

void IdeChannel::mount_disk_(IdeDriveSelect drive) noexcept {
    if (!vfs_ || !card_) {
        units_.at(drive).mounted = units_.at(drive).configured;
        engine_.eject(drive, wire_);
        units_.at(drive).tray = Tray::Fixed;
        return;
    }
    if (insert_disk_(drive))
        return;

    io_faults_.add();
    engine_.eject(drive, wire_);
    units_.at(drive).tray = Tray::Fixed;
}

bool IdeChannel::insert_disk_(IdeDriveSelect drive) noexcept {
    if (!vfs_ || !card_)
        return false;
    const std::string_view path = units_.at(drive).configured.view();
    std::unique_ptr<svc::IDiskImage> image;
    if (auto opened = svc::open_disk_image_as_permitted(*vfs_, *card_, path, formats_))
        image = std::move(*opened);
    if (!image)
        return false;
    const proto::FileSize size = image->size();
    const std::optional<svc::VhdSidecar> sidecar = sidecar_of_(path);
    const svc::DiskGeometryGuess guess = geometry_.guess_named(*image, path);
    IdeMedia media = IdeMedia::of(size, guess.shape, sidecar);
    if (guess.header_blocks != proto::BlockCount{}) {
        media = media.behind_header();
        image = svc::RdbVirtualImage::wrap(
            std::move(image),
            guess.header_blocks,
            media.geometry,
            svc::RdbUnit::of(row_.units.at(drive))
        );
    }
    engine_.insert(
        drive,
        IdeEngine::Mount{.image = std::move(image), .media = media, .name = infra::basename(path)},
        wire_
    );
    units_.at(drive).tray = Tray::Fixed;
    units_.at(drive).mounted = units_.at(drive).configured;
    return true;
}

bool IdeChannel::insert_disc_(IdeDriveSelect drive) noexcept {
    if (!vfs_)
        return false;
    const std::string_view path = units_.at(drive).configured.view();
    auto disc = AtapiDisc::open(*vfs_, path);
    if (!disc)
        return false;
    engine_
        .insert_disc(drive, IdeEngine::DiscMount{std::move(*disc), infra::basename(path)}, wire_);
    units_.at(drive).tray = Tray::Loaded;
    units_.at(drive).mounted = units_.at(drive).configured;
    return true;
}

void IdeChannel::mount_disc_or_disk_(IdeDriveSelect drive, MountWhen when) noexcept {
    if (insert_disc_(drive))
        return;
    if (when == MountWhen::AtOnce) {
        refused_mounts_.add();
        serve_empty_(drive);
        return;
    }
    if (insert_disk_(drive))
        return;
    io_faults_.add();
    serve_empty_(drive);
    units_.at(drive).mounted.clear();
}

void IdeChannel::mount_disc_(IdeDriveSelect drive, MountWhen when) noexcept {
    if (insert_disc_(drive))
        return;
    io_faults_.add();
    if (when == MountWhen::AtOnce || hot_swap_allowed_(drive)) {

        engine_.insert_disc(drive, IdeEngine::DiscMount{}, wire_);
        units_.at(drive).tray = Tray::Empty;
        if (when == MountWhen::AtOnce)
            units_.at(drive).mounted = units_.at(drive).configured;
        return;
    }
    engine_.eject(drive, wire_);
    units_.at(drive).tray = Tray::Fixed;
}

void IdeChannel::hot_mount_(IdeDriveSelect drive) noexcept {
    wire_.clear();
    wire_.begin(row_.units.at(drive));
    units_.at(drive).armed = false;
    mount_(drive, MountWhen::AtOnce);
}

void IdeChannel::apply_armed_() noexcept {
    for (const IdeDriveSelect drive : kDrives) {
        const std::string_view path = units_.at(drive).configured.view();
        const bool empty = path.empty();
        const bool empty_moved = empty && units_.at(drive).tray != empty_tray_(drive);
        if (!units_.at(drive).armed && !empty_moved)
            continue;
        units_.at(drive).armed = false;
        if (!empty && path == units_.at(drive).mounted.view())
            continue;
        mount_(drive, MountWhen::Reset);
    }
}

void IdeChannel::latch_hot_swap_(const proto::user_io::PollFrame& block) noexcept {
    const proto::ReplyWord head = block.reply(proto::ReplyIndex{});
    for (const IdeDriveSelect drive : kDrives) {
        const std::optional<HotSwapBit>& bit = row_.hot_swap.at(drive);
        units_.at(drive).allow = bit ? bit->allows(head) : units_.at(drive).removable;
    }
}

proto::DiskAct IdeChannel::start(
    const proto::user_io::PollFrame& block,
    std::span<std::byte, proto::kDiskActBytes> bytes,
    infra::OptRef<proto::link::IReplySource> replies
) noexcept {
    TASTY_SEAT_BODY(IdeChannel);
    const std::optional<IdeRequest> request = asks(block);
    if (open_)
        cut_();
    presented_ = true;
    last_ = request;

    if (row_.arms == ArmRule::HoldOnly && last_ != IdeRequest::Reset) {
        for (const IdeDriveSelect drive : kDrives)
            units_.at(drive).armed = false;
    }

    if (!wire_.empty() && last_ != IdeRequest::Reset) {
        open_ = true;
        const proto::DiskAct act = wire_.next(engine_, bytes, replies);
        if (act.kind() == proto::DiskAct::Kind::None)
            open_ = false;
        return act;
    }
    wire_.clear();
    open_ = false;
    if (!request) {
        if (block.reply(proto::ReplyIndex{}).intersects(row_.request))
            unknown_.add();
        return proto::DiskAct::none();
    }
    if (*request == IdeRequest::None)
        return proto::DiskAct::none();

    if (*request == IdeRequest::Reset) {
        latch_hot_swap_(block);
        const IdeTaskFile presented = IdeTaskFile::decode(
            IdeTaskFile::image_of(block, row_.task_file_at)
        );
        selected_ = presented.drive;
        wire_.begin(row_.units.at(selected_));
        apply_armed_();
        engine_.reset(presented, wire_);
        engine_.idle(wire_);
    } else if (*request == IdeRequest::Command) {
        const IdeTaskFile presented = IdeTaskFile::decode(
            IdeTaskFile::image_of(block, row_.task_file_at)
        );
        selected_ = presented.drive;
        wire_.begin(row_.units.at(selected_));
        engine_.command(presented, wire_);
    } else {
        wire_.begin(row_.units.at(selected_));
        engine_.data_request(wire_);
    }
    open_ = true;
    const proto::DiskAct act = wire_.next(engine_, bytes, replies);
    if (act.kind() == proto::DiskAct::Kind::None)
        open_ = false;
    return act;
}

proto::DiskAct IdeChannel::resume(
    std::span<std::byte, proto::kDiskActBytes> bytes,
    infra::OptRef<IRemountAsk> ask,
    infra::OptRef<proto::link::IReplySource> replies
) noexcept {
    TASTY_SEAT_BODY(IdeChannel);
    if (!open_)
        return proto::DiskAct::none();
    proto::DiskAct act = wire_.next(engine_, bytes, replies);
    if (act.kind() != proto::DiskAct::Kind::None)
        return act;
    if (wire_.receive_done()) {
        wire_.received_taken();
        engine_.received(wire_, ask);
        act = wire_.next(engine_, bytes, replies);
        if (act.kind() != proto::DiskAct::Kind::None)
            return act;
    }
    open_ = false;
    return proto::DiskAct::none();
}

void IdeChannel::release() noexcept {
    TASTY_SEAT_BODY(IdeChannel);
    engine_.forget();
    wire_.clear();
    open_ = false;
    units_ = {};
    last_.reset();
    presented_ = false;
}

void IdeChannel::restore_volumes() noexcept {
    TASTY_SEAT_BODY(IdeChannel);
    engine_.restore_volumes();
}

infra::OptRef<AtapiDrive> IdeChannel::playing_drive() noexcept {
    return engine_.playing_drive();
}

}
