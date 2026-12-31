// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/file_slot_backend.h"

#include <cerrno>
#include <optional>
#include <string_view>
#include <utility>

#include "infra/byte_view.h"
#include "infra/errno.h"
#include "infra/path_parts.h"
#include "infra/prelude.h"
#include "os/raw_monotonic_clock.h"
#include "svc/save_stage_keeper.h"
#include "svc/staged_save.h"
#include "svc/track_image.h"
#include "svc/vfs.h"

namespace mister::svc {
namespace {

template <std::size_t... I>
SaveSlotBackends make_backends(
    std::index_sequence<I...>,
    const Vfs& vfs,
    SaveStageKeeper& keeper,
    MountRefusalCell& refusals
) noexcept {
    return SaveSlotBackends{((void)I, FileSlotBackend{vfs, keeper, refusals})...};
}

std::unexpected<Error> no_file(infra::ErrorSite at) noexcept {
    return std::unexpected(Error{Errc::not_found, at, 0});
}

std::unexpected<Error> absent(infra::ErrorSite at) noexcept {
    return std::unexpected(infra::Errno{ENOENT}.refusal(Errc::not_found, at));
}

}

SaveSlotBackends make_save_slot_backends(
    const Vfs& vfs,
    SaveStageKeeper& keeper,
    MountRefusalCell& refusals
) noexcept {
    return make_backends(std::make_index_sequence<proto::kBlockSlots>{}, vfs, keeper, refusals);
}

FileSlotBackend::FileSlotBackend(
    const Vfs& vfs,
    SaveStageKeeper& keeper,
    MountRefusalCell& refusals
) noexcept
    : keeper_(keeper),
      refusals_(refusals),
      in_place_(vfs),
      coded_(vfs),
      staged_(keeper) {}

FileSlotBackend::ISlotFile& FileSlotBackend::serving_() noexcept {
    switch (serves_) {
        case Serves::InPlace:
            return in_place_;
        case Serves::Coded:
            return coded_;
        case Serves::Staged:
            return staged_;
    }
    return in_place_;
}

const FileSlotBackend::ISlotFile& FileSlotBackend::serving_() const noexcept {
    switch (serves_) {
        case Serves::InPlace:
            return in_place_;
        case Serves::Coded:
            return coded_;
        case Serves::Staged:
            return staged_;
    }
    return in_place_;
}

void FileSlotBackend::close_() noexcept {
    serving_().close();
    serves_ = Serves::InPlace;
}

Ex<proto::FileSize> FileSlotBackend::open_extent(
    proto::SlotIndex slot,
    const BlockCtl::StorageOrder& order
) {
    TASTY_SEAT_BODY(FileSlotBackend);
    close_();
    if (!in_place_.take_path(order))
        return no_file(ERR_SITE());
    in_place_.make_parent();

    if (order.formats().empty())
        return in_place_.open_file();
    auto extent = coded_.open(in_place_.path(), order.formats());
    if (extent) {
        serves_ = Serves::Coded;
    } else if (const std::optional<MountRefusal> why = refusal_in(extent.error())) {

        refusals_.publish(MountRefusalNote{.slot = slot, .reason = *why});
    }
    return extent;
}

Ex<proto::FileSize> FileSlotBackend::open_save_extent(
    proto::SlotIndex,
    const BlockCtl::StorageOrder& order,
    infra::OptRef<const BlankSaveSpec> blank
) {
    TASTY_SEAT_BODY(FileSlotBackend);
    close_();
    if (!in_place_.take_path(order))
        return no_file(ERR_SITE());
    in_place_.make_parent();
    auto grant = keeper_.adopt(in_place_.path(), blank);
    if (!grant)
        return std::unexpected(grant.error());
    if (!grant->has_value()) {
        in_place_.counted_by(keeper_);
        return in_place_.open_file();
    }
    staged_.hold((*grant)->key);
    serves_ = Serves::Staged;
    if (!(*grant)->extent)
        return absent(ERR_SITE());
    return *(*grant)->extent;
}

Ex<infra::ByteCount> FileSlotBackend::read_at(proto::FileOffset at, std::span<std::byte> dst) {
    TASTY_SEAT_BODY(FileSlotBackend);
    return serving_().read_at(at, dst);
}

Ex<infra::ByteCount> FileSlotBackend::write_at(
    proto::FileOffset at,
    std::span<const std::byte> src
) {
    TASTY_SEAT_BODY(FileSlotBackend);
    const os::RawMonotonicClock::time_point began = keeper_.write_begins();
    auto n = write_slot_(at, src);
    keeper_.note_write_took(began);
    return n;
}

Ex<infra::ByteCount> FileSlotBackend::write_slot_(
    proto::FileOffset at,
    std::span<const std::byte> src
) {

    const bool drive = serves_ == Serves::Coded;
    if (drive)
        keeper_.note_image_write();
    auto n = serving_().write_at(at, src);
    if (drive)
        keeper_.note_image_write();
    if (!n && staged_.outgrown(n.error()))
        return demote_(at, src);
    return n;
}

Ex<infra::ByteCount> FileSlotBackend::demote_(
    proto::FileOffset at,
    std::span<const std::byte> src
) {
    if (auto d = staged_.demote(); !d)
        return std::unexpected(d.error());
    serves_ = Serves::InPlace;
    in_place_.counted_by(keeper_);

    if (auto e = in_place_.open_file(); !e && e.error().code != Errc::not_found)
        return std::unexpected(e.error());
    return in_place_.write_at(at, src);
}

Ex<proto::FileSize> FileSlotBackend::create(std::span<const std::byte> first) {
    TASTY_SEAT_BODY(FileSlotBackend);
    const os::RawMonotonicClock::time_point began = keeper_.write_begins();
    auto size = serving_().create(first);
    keeper_.note_write_took(began);
    return size;
}

Ex<void> FileSlotBackend::flush() {
    TASTY_SEAT_BODY(FileSlotBackend);
    return serving_().flush();
}

proto::TrackShape FileSlotBackend::track_shape() const noexcept {
    TASTY_SEAT_BODY(FileSlotBackend);
    if (auto track = serving_().track_image())
        return track->track_shape();
    return {};
}

Ex<infra::ByteCount> FileSlotBackend::read_track(
    const proto::TrackShape::Ask& ask,
    std::span<std::byte> dst
) {
    TASTY_SEAT_BODY(FileSlotBackend);
    auto track = serving_().track_image();
    if (!track)
        return std::unexpected(Error{Errc::unimplemented, ERR_SITE(), 0});
    return track->read_track(ask, dst);
}

Ex<void> FileSlotBackend::write_track(
    const proto::TrackShape::Ask& ask,
    std::span<const std::byte> src
) {
    TASTY_SEAT_BODY(FileSlotBackend);
    auto track = serving_().track_image();
    if (!track)
        return std::unexpected(Error{Errc::unimplemented, ERR_SITE(), 0});
    const os::RawMonotonicClock::time_point began = keeper_.write_begins();
    keeper_.note_image_write();
    const Ex<void> wrote = track->write_track(ask, src);
    keeper_.note_image_write();
    keeper_.note_write_took(began);
    return wrote;
}

void FileSlotBackend::release(proto::SlotIndex) noexcept {
    TASTY_SEAT_BODY(FileSlotBackend);
    close_();
}

proto::MediaAccess FileSlotBackend::media_access() const noexcept {
    TASTY_SEAT_BODY(FileSlotBackend);
    return serving_().access();
}

bool FileSlotBackend::InPlace::take_path(const BlockCtl::StorageOrder& order) noexcept {
    TASTY_SEAT_BODY(InPlace);

    if (!path_.assign(infra::as_text(order.view())) || path_.view().empty()) {
        path_.clear();
        return false;
    }
    return true;
}

void FileSlotBackend::InPlace::make_parent() {
    TASTY_SEAT_BODY(InPlace);

    if (const std::optional<std::string_view> dir = infra::nested_dir(path_.view())) {
        (void)card_.ensure_dir(*dir);
    }
}

Ex<proto::FileSize> FileSlotBackend::InPlace::open_file() {
    TASTY_SEAT_BODY(InPlace);
    file_.reset();
    const bool barred = vfs_.probe().write_protected(path_.view());
    access_ = barred ? proto::MediaAccess::ReadOnly : proto::MediaAccess::ReadWrite;
    auto f = barred ? vfs_.open(path_.view(), OpenMode::Read)
                    : card_.open(path_.view(), OpenMode::ReadWrite);

    if (!barred && !f && f.error().code != Errc::not_found) {
        if (auto read_only = vfs_.open(path_.view(), OpenMode::Read)) {
            f = std::move(read_only);
            access_ = proto::MediaAccess::ReadOnly;
        }
    }

    if (!f)
        return std::unexpected(f.error());
    auto size = (*f)->size();
    if (!size)
        return std::unexpected(size.error());
    file_ = std::move(*f);
    return *size;
}

void FileSlotBackend::InPlace::counted_by(SaveStageKeeper& keeper) noexcept {
    TASTY_SEAT_BODY(InPlace);
    keeper.note_in_place_opened();
    counted_by_ = infra::OptRef<SaveStageKeeper>{keeper};
}

Ex<infra::ByteCount> FileSlotBackend::InPlace::read_at(
    proto::FileOffset at,
    std::span<std::byte> dst
) {
    TASTY_SEAT_BODY(InPlace);
    if (file_ == nullptr)
        return no_file(ERR_SITE());
    auto n = file_->read_at(at, dst);
    if (!n)
        return std::unexpected(n.error());
    return infra::ByteCount{*n};
}

Ex<infra::ByteCount> FileSlotBackend::InPlace::write_at(
    proto::FileOffset at,
    std::span<const std::byte> src
) {
    TASTY_SEAT_BODY(InPlace);
    if (file_ == nullptr)
        return no_file(ERR_SITE());
    auto n = file_->write_at(at, src);

    if (n) {
        if (auto r = file_->flush(); !r)
            return std::unexpected(r.error());
    }
    if (!n)
        return std::unexpected(n.error());
    return infra::ByteCount{*n};
}

Ex<proto::FileSize> FileSlotBackend::InPlace::create(std::span<const std::byte> first) {
    TASTY_SEAT_BODY(InPlace);
    const std::string_view path = path_.view();
    if (path.empty())
        return no_file(ERR_SITE());

    auto f = card_.open(path, OpenMode::Create);
    if (!f)
        return std::unexpected(f.error());
    if (auto w = (*f)->write_all_at(proto::kFileStart, first); !w) {
        return std::unexpected(w.error());
    }
    if (auto r = (*f)->flush(); !r)
        return std::unexpected(r.error());
    card_.sync_parent_dir(path);
    file_ = std::move(*f);
    access_ = proto::MediaAccess::ReadWrite;
    return proto::FileSize{first.size()};
}

Ex<void> FileSlotBackend::InPlace::flush() {
    TASTY_SEAT_BODY(InPlace);
    if (file_ == nullptr)
        return {};
    return file_->flush();
}

proto::MediaAccess FileSlotBackend::InPlace::access() const noexcept {
    TASTY_SEAT_BODY(InPlace);
    return access_;
}

void FileSlotBackend::InPlace::close() noexcept {
    TASTY_SEAT_BODY(InPlace);
    file_.reset();
    access_ = proto::MediaAccess::ReadWrite;
    if (counted_by_)
        counted_by_->note_in_place_closed();
    counted_by_ = {};
}

Ex<proto::FileSize> FileSlotBackend::Coded::open(
    std::string_view path,
    std::span<const DiskFormatRow> rows
) {
    TASTY_SEAT_BODY(Coded);
    image_.reset();
    auto image = open_disk_image_as_permitted(vfs_, card_, path, rows);
    if (!image)
        return std::unexpected(image.error());
    image_ = std::move(*image);
    return image_->size();
}

Ex<infra::ByteCount> FileSlotBackend::Coded::read_at(
    proto::FileOffset at,
    std::span<std::byte> dst
) {
    TASTY_SEAT_BODY(Coded);
    if (image_ == nullptr)
        return no_file(ERR_SITE());
    auto n = image_->read_at(at, dst);
    if (!n)
        return std::unexpected(n.error());
    return infra::ByteCount{*n};
}

Ex<infra::ByteCount> FileSlotBackend::Coded::write_at(
    proto::FileOffset at,
    std::span<const std::byte> src
) {
    TASTY_SEAT_BODY(Coded);
    if (image_ == nullptr)
        return no_file(ERR_SITE());

    auto n = image_->write_at(at, src);
    if (!n)
        return std::unexpected(n.error());
    return infra::ByteCount{*n};
}

Ex<proto::FileSize> FileSlotBackend::Coded::create(std::span<const std::byte>) {
    TASTY_SEAT_BODY(Coded);

    return no_file(ERR_SITE());
}

Ex<void> FileSlotBackend::Coded::flush() {
    TASTY_SEAT_BODY(Coded);
    return {};
}

infra::OptRef<ITrackImage> FileSlotBackend::Coded::track_image() const noexcept {
    TASTY_SEAT_BODY(Coded);
    if (image_ == nullptr)
        return {};
    return image_->track_image();
}

proto::MediaAccess FileSlotBackend::Coded::access() const noexcept {
    TASTY_SEAT_BODY(Coded);
    return image_ != nullptr && !image_->writable() ? proto::MediaAccess::ReadOnly
                                                    : proto::MediaAccess::ReadWrite;
}

void FileSlotBackend::Coded::close() noexcept {
    TASTY_SEAT_BODY(Coded);
    image_.reset();
}

void FileSlotBackend::Staged::hold(proto::StageKey key) noexcept {
    TASTY_SEAT_BODY(Staged);
    key_ = key;
}

bool FileSlotBackend::Staged::outgrown(const Error& e) const noexcept {
    TASTY_SEAT_BODY(Staged);
    return key_.has_value() && StagedSave::is_too_large(e);
}

Ex<void> FileSlotBackend::Staged::demote() {
    TASTY_SEAT_BODY(Staged);
    if (!key_)
        return no_file(ERR_SITE());
    if (auto d = keeper_.demote(*key_); !d)
        return d;
    key_.reset();
    return {};
}

Ex<infra::ByteCount> FileSlotBackend::Staged::read_at(
    proto::FileOffset at,
    std::span<std::byte> dst
) {
    TASTY_SEAT_BODY(Staged);
    if (!key_)
        return no_file(ERR_SITE());
    return keeper_.read(*key_, at, dst);
}

Ex<infra::ByteCount> FileSlotBackend::Staged::write_at(
    proto::FileOffset at,
    std::span<const std::byte> src
) {
    TASTY_SEAT_BODY(Staged);
    if (!key_)
        return no_file(ERR_SITE());
    return keeper_.write(*key_, at, src);
}

Ex<proto::FileSize> FileSlotBackend::Staged::create(std::span<const std::byte> first) {
    TASTY_SEAT_BODY(Staged);
    if (!key_)
        return no_file(ERR_SITE());
    return keeper_.create(*key_, first);
}

Ex<void> FileSlotBackend::Staged::flush() {
    TASTY_SEAT_BODY(Staged);
    return {};
}

proto::MediaAccess FileSlotBackend::Staged::access() const noexcept {
    TASTY_SEAT_BODY(Staged);
    return proto::MediaAccess::ReadWrite;
}

void FileSlotBackend::Staged::close() noexcept {
    TASTY_SEAT_BODY(Staged);
    if (key_)
        keeper_.retire(*key_);
    key_.reset();
}

}
