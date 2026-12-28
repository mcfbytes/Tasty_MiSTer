// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/nib_codec.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>

#include "infra/errno.h"
#include "infra/prelude.h"
#include "infra/span_cut.h"
#include "svc/six_and_two.h"

namespace mister::svc {
namespace {

using infra::affine::first;
using infra::affine::first_clamped;
using infra::affine::from;

using Bytes = std::span<const std::byte>;

using SectorTrack = std::array<std::byte, kDosTrackBytes.file_word<std::size_t>()>;

using RingTrack = std::
    array<std::byte, (kNibTrackBytes + kTrackBlockBytes).file_word<std::size_t>()>;
static_assert(kTrackBlockBytes >= kNibSectorBytes, "a field split by the track's end is whole");

constexpr std::byte kZeroByte{};

[[nodiscard]] Ex<void> read_zero_filled(
    IFile& file,
    proto::FileOffset at,
    std::span<std::byte> dst
) {
    while (!dst.empty()) {
        const auto got = file.read_at(at, dst);
        if (!got)
            return std::unexpected(got.error());
        if (got->empty())
            break;
        at += proto::FileSize::of(*got);
        dst = got->past_in(dst);
    }
    std::ranges::fill(dst, kZeroByte);
    return {};
}

[[nodiscard]] std::optional<TrackSector> home_of(
    const NibSectorWalk::Found& found,
    NibTrack track,
    FileSectorOrder order
) noexcept {
    if (found.track != track.address())
        return std::nullopt;
    const std::optional<TrackSector> dos = found.place_in_track();
    if (!dos)
        return std::nullopt;
    return dos->home_in(order);
}

}

NibCodec::NibCodec(std::unique_ptr<IFile> file, FileSectorOrder order, bool writable) noexcept
    : file_(std::move(file)),
      order_(order),
      writable_(writable) {}

Ex<std::unique_ptr<IDiskImage>> NibCodec::open(
    std::unique_ptr<IFile> file,
    FileSectorOrder order,
    bool writable
) {
    TASTY_SEAT_BODY(NibCodec);
    std::unique_ptr<NibCodec> codec{new NibCodec(std::move(file), order, writable)};
    for (std::optional<NibTrack> track = NibTrack{}; track; track = track->next()) {
        if (auto e = codec->encode_track_(*track); !e)
            return std::unexpected(e.error());
    }
    return std::unique_ptr<IDiskImage>{std::move(codec)};
}

Ex<void> NibCodec::encode_track_(NibTrack track) {
    SectorTrack source{};
    if (auto r = read_zero_filled(*file_, track.source_start(), source); !r)
        return r;
    encode_nib_track_in_order(
        track,
        order_,
        source,
        track.nibbles_in(std::span<std::byte>{image_})
    );
    return {};
}

FileSize NibCodec::size() const noexcept {
    TASTY_SEAT_BODY(NibCodec);
    return kNibImageBytes;
}

bool NibCodec::writable() const noexcept {
    TASTY_SEAT_BODY(NibCodec);
    return writable_;
}

Ex<infra::ByteCount> NibCodec::read_at(proto::FileOffset at, std::span<std::byte> dst) {
    TASTY_SEAT_BODY(NibCodec);
    if (!kNibImageBytes.holds(at))
        return infra::ByteCount{};
    const Bytes rest = from(Bytes{image_}, at);
    const Bytes served = rest.first(std::min(rest.size(), dst.size()));
    std::ranges::copy(served, dst.begin());
    return infra::ByteCount{served.size()};
}

Ex<infra::ByteCount> NibCodec::write_at(proto::FileOffset at, std::span<const std::byte> src) {
    TASTY_SEAT_BODY(NibCodec);
    if (!writable_)
        return std::unexpected(infra::Errno{EROFS}.refusal(Errc::io, ERR_SITE()));
    for (Bytes rest = src; !rest.empty();) {
        const Bytes act = first_clamped(rest, kTrackBlockBytes);
        if (auto r = write_act_(at, act); !r)
            return std::unexpected(r.error());
        at += proto::FileSize::of(act);
        rest = rest.subspan(act.size());
    }
    return infra::ByteCount{src.size()};
}

Ex<void> NibCodec::write_act_(proto::FileOffset at, std::span<const std::byte> act) {
    const std::optional<NibTrack> track = NibTrack::holding(at);
    if (!track)
        return {};
    if (pending_.track != track) {
        const std::optional<NibTrack> dropped = pending_.track;
        pending_ = Pending{.track = track};

        if (dropped) {
            if (auto e = encode_track_(*dropped); !e)
                return e;
        }
    }
    const proto::FileSize into = at - track->image_start();
    const std::span<std::byte> room = from(track->nibbles_in(std::span<std::byte>{image_}), into);
    const Bytes taken = act.first(std::min(act.size(), room.size()));
    std::ranges::copy(taken, room.begin());
    if (const std::optional<TrackBlock> block = TrackBlock::landing(into, taken))
        pending_.blocks = pending_.blocks.with(*block);
    if (pending_.blocks != TrackBlocks::all())
        return {};
    pending_ = Pending{};
    return store_track_(*track);
}

Ex<void> NibCodec::store_track_(NibTrack track) {
    RingTrack ring{};
    const Bytes nibbles = track.nibbles_in(Bytes{image_});
    const auto end = std::ranges::copy(nibbles, ring.begin()).out;
    std::ranges::copy(first(nibbles, kTrackBlockBytes), end);

    SectorTrack sectors{};
    if (auto r = read_zero_filled(*file_, track.source_start(), sectors); !r)
        return r;
    SectorSet good{};
    NibSectorWalk walk{ring};
    for (std::optional<NibSectorWalk::Found> found = walk.next(); found; found = walk.next()) {
        const std::optional<TrackSector> home = home_of(*found, track, order_);
        if (!home)
            continue;
        std::ranges::copy(found->data, home->bytes_in(std::span<std::byte>{sectors}).begin());
        good = good.with(*home);
    }
    Ex<void> stored{};
    if (!good.empty())
        stored = file_->write_all_at(track.source_start(), sectors);
    if (!good.empty() && stored)
        stored = file_->flush();

    if (auto e = encode_track_(track); !e && stored)
        return e;
    return stored;
}

}
