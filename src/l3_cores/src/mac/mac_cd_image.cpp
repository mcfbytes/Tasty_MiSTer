// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/mac/mac_cd_image.h"

#include <algorithm>
#include <cstring>
#include <string>

#include "cores/mac/image_ext.h"
#include "cores/mac/mac_windows.h"
#include "infra/byte_view.h"
#include "infra/error.h"
#include "svc/disc/disc_engine.h"

namespace mister::cores::mac {

namespace {

constexpr std::size_t kFrameBytes = svc::disc::kRawFrameBytes;

constexpr proto::BlockSize kSector{svc::disc::kUserDataBytes};
constexpr proto::BlockSize kRawSector{svc::disc::kRawFrameBytes};
constexpr proto::BlockSize kMode2Cooked{2336};

constexpr proto::FileSize kCookedSubheader{8};
constexpr proto::FileSize kMode1Header{16};
constexpr proto::FileSize kMode2Header{24};
constexpr proto::BlockCount kOneBlock{1};

constexpr svc::disc::CuePolicy kCuePolicy{
    .sub_naming = svc::disc::CuePolicy::SubNaming::None,
    .program = svc::disc::CuePolicy::Program::FileChain,
};

[[nodiscard]] bool volume_descriptor(std::span<const std::byte> at) noexcept {
    constexpr std::string_view kIso{"\x01"
                                    "CD001"};
    constexpr std::string_view kHighSierra{"\x01"
                                           "CDROM"};
    const auto text = infra::byte_cast<const char>(at);
    const std::string_view seen(text.data(), text.size());
    return seen.starts_with(kIso) || seen.starts_with(kHighSierra);
}

[[nodiscard]] proto::Lba track_data_end(const svc::disc::Toc& toc, svc::TrackIndex at) noexcept {
    const svc::disc::Track& t = toc.tracks[at];
    const svc::TrackIndex next = at + svc::TrackCount{1};
    if (!toc.last.contains(next))
        return t.end;
    const svc::disc::Track& after = toc.tracks[next];
    if (t.end != after.start || t.end - t.start < after.pregap)
        return t.end;
    return t.end - after.pregap;
}

}

constexpr proto::FileSize MacCdImage::user_at_(bool mode2, proto::BlockSize sector) noexcept {
    if (sector == kSector)
        return {};
    if (sector == kMode2Cooked)
        return kCookedSubheader;
    return mode2 ? kMode2Header : kMode1Header;
}

void MacCdImage::publish_() noexcept {
    if (reads_cell_)
        reads_cell_->publish(reads_);
}

void MacCdImage::close_() noexcept {
    file_.reset();
    if (const auto engine = disc_.engine(); engine && engine->mounted())
        engine->unmount();
    served_ = Served::Nothing;
    tracks_.reset();
    data_track_.reset();
    sectors_ = {};
    toc_block_.fill(std::byte{0});
}

void MacCdImage::release(proto::SlotIndex) noexcept {
    TASTY_SEAT_BODY(MacCdImage);
    close_();
}

proto::MediaAccess MacCdImage::media_access() const noexcept {
    TASTY_SEAT_BODY(MacCdImage);
    switch (served_) {
        case Served::Nothing:
            return proto::MediaAccess::ReadWrite;
        case Served::Flat:
            return flat_access_;
        case Served::Raw:
        case Served::Disc:
            break;
    }
    return proto::MediaAccess::ReadOnly;
}

Ex<infra::ByteCount> MacCdImage::write_at(proto::FileOffset, std::span<const std::byte>) {
    TASTY_SEAT_BODY(MacCdImage);
    return std::unexpected(Error{Errc::io, ERR_SITE(), 0});
}

Ex<proto::FileSize> MacCdImage::open_extent(
    proto::SlotIndex,
    const svc::BlockCtl::StorageOrder& order
) {
    TASTY_SEAT_BODY(MacCdImage);
    close_();
    const auto text = infra::byte_cast<const char>(order.view());
    const std::string path(text.data(), text.size());
    const Ex<proto::FileSize> opened = kChdExt.names(path) || kCueExt.names(path) ? open_disc_(path)
                                                                                  : open_raw_(path);
    if (!opened)
        close_();
    reads_.mount = reads_.mount.next();
    reads_.data_reads = {};
    reads_.translated = served_ == Served::Raw || served_ == Served::Disc;
    publish_();
    return opened;
}

proto::FileSize MacCdImage::settle_(const svc::disc::Toc& toc) {
    const std::optional<svc::TrackIndex> data = first_data_track(toc);
    toc_block_ = mcda_toc(toc, data, block_);
    tracks_ = MacCdToc::of(toc);
    if (data) {
        data_track_ = toc.tracks[*data];
        sectors_ = track_data_end(toc, *data) - data_track_->start;
    } else {

        data_track_.reset();
        sectors_ = toc.end - proto::Lba{};
    }
    return kSector.bytes_of(sectors_);
}

Ex<proto::FileSize> MacCdImage::open_disc_(std::string_view path) {
    if (!disc_.engine()) {
        if (auto built = disc_.create(vfs_, kCuePolicy); !built)
            return std::unexpected(built.error());
    }
    svc::disc::DiscEngine& engine = *disc_.engine();
    if (auto mounted = engine.mount(path); !mounted)
        return std::unexpected(infra::refused(Errc::mount_failed));
    if (engine.toc().last.empty())
        return std::unexpected(infra::refused(Errc::mount_failed));
    served_ = Served::Disc;
    return settle_(engine.toc());
}

std::optional<MacCdImage::Layout> MacCdImage::probe_(svc::IFile& file) const {
    constexpr Layout kFlat{.sector = kSector, .user_at = {}, .mode2 = false};
    constexpr Layout kMode1Raw{.sector = kRawSector, .user_at = kMode1Header, .mode2 = false};
    constexpr std::array<Layout, 4> kCandidates{{
        kFlat,
        kMode1Raw,
        {.sector = kMode2Cooked, .user_at = kCookedSubheader, .mode2 = true},
        {.sector = kRawSector, .user_at = kMode2Header, .mode2 = true},
    }};
    constexpr proto::Lba kDescriptorSector{16};
    constexpr std::size_t kDescriptorBytes = 6;
    std::array<std::byte, kDescriptorBytes> seen{};
    for (const Layout& c : kCandidates) {
        const proto::FileOffset at = c.sector.position_of(kDescriptorSector) + c.user_at;
        if (file.read_exact_at(at, seen) && volume_descriptor(seen))
            return c;
    }

    constexpr std::byte kFill{0xFF};
    constexpr std::array<std::byte, 12> kSync{
        std::byte{},
        kFill,
        kFill,
        kFill,
        kFill,
        kFill,
        kFill,
        kFill,
        kFill,
        kFill,
        kFill,
        std::byte{}
    };
    std::array<std::byte, kSync.size()> head{};
    if (file.read_exact_at(proto::kFileStart, head) && head == kSync)
        return kMode1Raw;
    return std::nullopt;
}

Ex<proto::FileSize> MacCdImage::open_raw_(std::string_view path) {
    auto file = vfs_.open(path, svc::OpenMode::Read);
    if (!file)
        return std::unexpected(infra::refused(Errc::mount_failed));
    const auto size = (*file)->size();
    if (!size)
        return std::unexpected(infra::refused(Errc::mount_failed));
    const std::optional<Layout> found = probe_(**file);
    const Ex<svc::FileFacts> facts = (*file)->facts();

    flat_access_ = facts && facts->owner_may_write ? proto::MediaAccess::ReadWrite
                                                   : proto::MediaAccess::ReadOnly;
    file_ = std::move(*file);
    const bool flat = !found || found->sector == kSector;
    if (flat && block_ == McdaVersion::V1) {
        served_ = Served::Flat;
        return *size;
    }
    layout_ = found.value_or(Layout{.sector = kSector});
    served_ = Served::Raw;
    svc::disc::Toc toc{};
    svc::disc::Track& t = toc.tracks[svc::TrackIndex{}];
    t.number = svc::TrackIndex{}.number();
    t.type = layout_.mode2 ? svc::disc::TrackType::Mode2 : svc::disc::TrackType::Mode1;
    t.sector_size = layout_.sector.block_bytes();
    t.start = proto::Lba{};
    t.end = proto::end_lba(*size, layout_.sector);
    toc.end = t.end;
    toc.sector_size = layout_.sector.block_bytes();
    toc.close(svc::TrackCount{1});
    return settle_(toc);
}

void MacCdImage::read_sector_part_(
    proto::Lba sector,
    proto::FileSize from,
    std::span<std::byte> dst
) {
    if (!data_track_ || !sectors_.holds(sector, kOneBlock))
        return;
    if (served_ == Served::Raw) {
        const proto::FileOffset at = layout_.sector.position_of(sector) + layout_.user_at + from;
        if (!file_->read_exact_at(at, dst))
            std::memset(dst.data(), 0, dst.size());
        return;
    }
    const svc::disc::Track& t = *data_track_;
    const auto got = disc_.engine()->read_sector(t.start + (sector - proto::Lba{}), scratch_);
    const proto::FileSize user = user_at_(
        t.type == svc::disc::TrackType::Mode2,
        proto::BlockSize{t.sector_size}
    );
    const auto begin = (user + from).file_word<std::size_t>();
    if (!got || begin + dst.size() > got->size())
        return;
    std::memcpy(dst.data(), got->data() + begin, dst.size());
}

void MacCdImage::read_data_(proto::FileOffset at, std::span<std::byte> dst) {
    if (served_ == Served::Flat) {
        file_->read_prefix_at(at, dst);
        return;
    }
    const proto::FileSize one_sector = kSector.bytes_of(kOneBlock);
    std::size_t done = 0;
    while (done < dst.size()) {
        const proto::FileSize pos = (at - proto::kFileStart) + proto::FileSize{done};
        const proto::FileSize from = pos.bytes_past_whole(one_sector);
        const std::size_t n = std::min(
            (one_sector - from).file_word<std::size_t>(),
            dst.size() - done
        );
        read_sector_part_(proto::Lba{} + kSector.blocks_in(pos), from, dst.subspan(done, n));
        done += n;
    }
}

void MacCdImage::read_audio_(proto::Lba frame, std::span<std::byte> dst) {
    if (served_ != Served::Disc)
        return;
    svc::disc::DiscEngine& engine = *disc_.engine();
    for (std::size_t done = 0; done + kFrameBytes <= dst.size();
         done += kFrameBytes, frame += kOneBlock) {
        const auto track = engine.track_for_lba(frame);
        if (!track)
            continue;
        const svc::disc::Track& t = engine.toc().tracks[*track];

        if (t.type != svc::disc::TrackType::Cdda
            || frame < t.start
            || frame >= track_data_end(engine.toc(), *track))
            continue;
        const std::span<std::byte> out = dst.subspan(done, kFrameBytes);
        if (!engine.read_raw_frame(frame, out))
            std::memset(out.data(), 0, out.size());
    }
}

void MacCdImage::read_frame(proto::Lba frame, std::span<std::byte, svc::disc::kRawFrameBytes> dst) {
    TASTY_SEAT_BODY(MacCdImage);
    std::memset(dst.data(), 0, dst.size());
    read_audio_(frame, dst);
}

Ex<infra::ByteCount> MacCdImage::read_at(proto::FileOffset at, std::span<std::byte> dst) {
    TASTY_SEAT_BODY(MacCdImage);
    std::memset(dst.data(), 0, dst.size());
    if (served_ == Served::Nothing)
        return infra::ByteCount{dst.size()};
    if (kCdAudio.holds_byte(at)) {

        read_audio_(proto::Lba{} + kRawSector.blocks_in(at - kCdAudio.first_byte()), dst);
    } else if (kCdToc.holds_byte(at)) {
        if (served_ != Served::Flat) {
            const std::size_t from = (at - kCdToc.first_byte()).file_word<std::size_t>();
            const std::size_t n = std::min(toc_block_.size() - from, dst.size());
            std::memcpy(dst.data(), toc_block_.data() + from, n);
        }
    } else if (kCdData.holds_byte(at)) {
        reads_.data_reads = reads_.data_reads.next();
        publish_();
        read_data_(at, dst);
    }
    return infra::ByteCount{dst.size()};
}

}
