// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/woz525_codec.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "infra/byte_count.h"
#include "infra/span_cut.h"
#include "svc/nib_track.h"
#include "svc/six_and_two.h"
#include "svc/woz_bits.h"
#include "svc/woz_format.h"

namespace mister::svc {
namespace {

using infra::affine::first;
using infra::affine::first_clamped;
using infra::affine::from;
using Bytes = std::span<const std::byte>;
using Out = std::span<std::byte>;

constexpr proto::BlockCount kBlocksPerTrack{13};
constexpr proto::FileOffset kFirstTrack = woz::kBlock.position_of(woz::kFirstBitsBlock);
static_assert(
    woz::kBlock.bytes_of(kBlocksPerTrack) == kNibTrackBytes,
    "iigs_fmt.cpp:413-415: a nibble track fills its 13 blocks exactly"
);
static_assert(
    kFirstTrack + kNibImageBytes == proto::kFileStart + kWoz525ImageBytes,
    "iigs_fmt.cpp:417: WOZ525_SIZE is the 1,536 header bytes and 35 tracks"
);

constexpr std::size_t kFramedBytes = (woz::kBlock.bytes_of(kBlocksPerTrack)
                                      + woz::kWrapBits.bytes_covering())
                                         .file_word<std::size_t>();

using DosTrack = std::array<std::byte, kDosTrackBytes.file_word<std::size_t>()>;

[[nodiscard]] FileSectorOrder sectors_of(Woz525Codec::SectorOrder order) noexcept {
    using Order = Woz525Codec::SectorOrder;
    return order == Order::ProDos ? FileSectorOrder::ProDos : FileSectorOrder::Dos;
}

void put_in_dos_order(Out dos, Bytes track, FileSectorOrder order) noexcept {
    for (std::optional<TrackSector> at = TrackSector{}; at; at = at->next())
        std::ranges::copy(at->home_in(order).bytes_in(track), at->bytes_in(dos).begin());
}

[[nodiscard]] std::vector<std::byte> nibbles_of(Bytes disk, FileSectorOrder order) {
    std::vector<std::byte> nib = kNibImageBytes.zeroed<std::vector<std::byte>>();
    for (std::optional<NibTrack> t = NibTrack{}; t; t = t->next()) {
        DosTrack dos{};
        put_in_dos_order(dos, t->sectors_in(disk), order);
        encode_nib_track(*t, dos, t->nibbles_in(Out{nib}));
    }
    return nib;
}

[[nodiscard]] SectorSet lay_sectors(
    Bytes framed,
    NibTrack track,
    FileSectorOrder order,
    Out into
) noexcept {
    SectorSet kept{};
    NibSectorWalk walk{framed};
    for (std::optional<NibSectorWalk::Found> s = walk.next(); s; s = walk.next()) {
        const std::optional<TrackSector> at = s->place_in_track();
        if (!at || s->track != track.address() || kept.contains(*at))
            continue;
        std::ranges::copy(s->data, at->home_in(order).bytes_in(into).begin());
        kept = kept.with(*at);
    }
    return kept;
}

constexpr std::byte kZeroByte{};

[[nodiscard]] constexpr woz::InfoFields info_fields(bool writes_back) noexcept {
    return {
        .type = woz::DiskType::Inch525,
        .creator = "MiSTer IIgs easy-WOZ 5.25",
        .sides = std::byte{1},
        .bit_timing = std::byte{32},
        .write_protected = !writes_back
    };
}

[[nodiscard]] woz::BitCount lay_bits(Bytes nibbles, Out blocks) noexcept {
    constexpr std::byte kMarkByte{0xD5};
    woz::BitWriter w{blocks};
    for (Bytes rest = nibbles; !rest.empty();) {
        const auto past = std::ranges::find_if(rest, [](std::byte nibble) {
            return nibble != woz::kSyncByte;
        });
        const Bytes run{rest.begin(), past};
        const Bytes after{past, rest.end()};
        if (run.empty()) {
            w.put(rest.front());
            rest = rest.subspan(1);
            continue;
        }
        if (after.empty() || after.front() == kMarkByte) {
            w.gap(woz::SyncRun::filling(infra::ByteCount{run.size()}));
        } else {
            w.put(run);
        }
        rest = after;
    }
    return w.count();
}

[[nodiscard]] bool lay_out_woz(Out woz, Bytes nib, bool writes_back) noexcept {
    std::ranges::fill(woz, kZeroByte);
    woz::put_header(woz, info_fields(writes_back));
    woz::put_track_data_size(woz, woz::kBlock.blocks_in(kNibImageBytes));
    const Out tmap = woz::tmap_of(woz);
    std::ranges::fill(tmap, woz::kNoTrack);
    const Out dir = woz::trks_of(woz);
    proto::Lba start = woz::kFirstBitsBlock;
    woz::TrackSlot slot{};
    for (std::optional<NibTrack> t = NibTrack{}; t; t = t->next(), slot = slot.next()) {
        slot.map_whole_track(tmap);
        const Out blocks = first(from(woz, woz::kBlock.position_of(start)), kNibTrackBytes);
        const woz::BitCount bits = lay_bits(t->nibbles_in(nib), blocks);
        if (!woz::put_track_entry(
                dir,
                slot,
                woz::TrackEntry{.start = start, .blocks = kBlocksPerTrack, .bits = bits}
            ))
            return false;
        start += kBlocksPerTrack;
    }
    if (!woz::put_largest_track(woz, kBlocksPerTrack))
        return false;
    woz::seal(woz);
    return true;
}

[[nodiscard]] Error not_convertible(infra::ErrorSite at) noexcept {
    return Error{Errc::bad_format, at, 0};
}

}

Woz525Codec::Woz525Codec(std::unique_ptr<IDiskImage> source, SectorOrder order, bool writes_back)
    : source_(std::move(source)),
      order_(order),
      writes_back_(writes_back),
      woz_(kWoz525ImageBytes.zeroed<std::vector<std::byte>>()) {}

Ex<std::unique_ptr<IDiskImage>> Woz525Codec::open(
    std::unique_ptr<IDiskImage> source,
    SectorOrder order,
    bool writes_back
) {
    TASTY_SEAT_BODY(Woz525Codec);
    auto payload = read_whole(*source);
    if (!payload)
        return std::unexpected(payload.error());
    const bool nibbles = order == SectorOrder::Nibble;
    if (proto::FileSize::of(std::span{*payload}) != (nibbles ? kNibImageBytes : kDosDiskBytes))
        return std::unexpected(not_convertible(ERR_SITE()));

    const std::vector<std::byte> nib = nibbles ? std::move(*payload)
                                               : nibbles_of(*payload, sectors_of(order));
    std::unique_ptr<Woz525Codec> codec{new Woz525Codec(std::move(source), order, writes_back)};
    if (!lay_out_woz(codec->woz_, nib, writes_back))
        return std::unexpected(not_convertible(ERR_SITE()));
    return std::unique_ptr<IDiskImage>{std::move(codec)};
}

FileSize Woz525Codec::size() const noexcept {
    TASTY_SEAT_BODY(Woz525Codec);
    return kWoz525ImageBytes;
}

bool Woz525Codec::writable() const noexcept {
    TASTY_SEAT_BODY(Woz525Codec);
    return writes_back_;
}

Ex<infra::ByteCount> Woz525Codec::read_at(proto::FileOffset at, std::span<std::byte> dst) {
    TASTY_SEAT_BODY(Woz525Codec);
    if (!kWoz525ImageBytes.holds(at))
        return infra::ByteCount{};
    const Bytes rest = from(Bytes{woz_}, at);
    const Bytes served = rest.first(std::min(rest.size(), dst.size()));
    std::ranges::copy(served, dst.begin());
    return infra::ByteCount{served.size()};
}

Ex<infra::ByteCount> Woz525Codec::write_at(proto::FileOffset at, std::span<const std::byte> src) {
    TASTY_SEAT_BODY(Woz525Codec);
    for (Bytes rest = src; !rest.empty();) {
        const Bytes act = first_clamped(rest, woz::kBlock.bytes_of(proto::BlockCount{1}));
        if (auto r = write_act_(at, act); !r)
            return std::unexpected(r.error());
        at += proto::FileSize::of(act);
        rest = rest.subspan(act.size());
    }
    return infra::ByteCount{src.size()};
}

Ex<void> Woz525Codec::write_act_(proto::FileOffset at, std::span<const std::byte> act) {
    const proto::FileSize block = woz::kBlock.bytes_of(proto::BlockCount{1});
    if (kWoz525ImageBytes.clamp_write(at, block.file_word<std::size_t>())
        == block.file_word<std::size_t>())
        std::ranges::copy(act, from(Out{woz_}, at).begin());
    if (!writes_back_)
        return {};
    const proto::Lba lba = proto::Lba{} + woz::kBlock.blocks_in(at - proto::kFileStart);
    const std::optional<woz::TrackSlot> slot = woz::track_closed_by(woz_, lba);
    if (!slot)
        return {};
    const std::optional<NibTrack> track = slot->nib_track();
    const std::optional<woz::TrackBits> bits = woz::TrackBits::of(woz_, *slot);
    if (!track || !bits || woz::disk_type(woz_) != woz::DiskType::Inch525)
        return {};
    std::array<std::byte, kFramedBytes> framed{};
    const infra::ByteCount latched = bits->frame(framed);
    return store_track_(*track, first(Bytes{framed}, latched));
}

Ex<void> Woz525Codec::store_track_(NibTrack track, std::span<const std::byte> framed) {
    DosTrack sectors{};
    const FileSectorOrder order = sectors_of(order_);
    if (order_ == SectorOrder::Nibble) {

        if (lay_sectors(framed, track, order, sectors) != SectorSet::all())
            return {};
        std::array<std::byte, kNibTrackBytes.file_word<std::size_t>()> nibbles{};
        encode_nib_track(track, sectors, nibbles);
        return write_all(*source_, track.image_start(), nibbles);
    }
    if (auto r = read_exact(*source_, track.source_start(), sectors); !r)
        return r;
    if (lay_sectors(framed, track, order, sectors).empty())
        return {};
    return write_all(*source_, track.source_start(), sectors);
}

}
