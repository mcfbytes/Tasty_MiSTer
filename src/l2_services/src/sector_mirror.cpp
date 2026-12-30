// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/sector_mirror.h"

#include <algorithm>
#include <array>
#include <span>
#include <tuple>
#include <utility>

#include "infra/affine.h"
#include "infra/span_cut.h"
#include "svc/gcr.h"
#include "svc/gcr_sector_map.h"

namespace mister::svc {

namespace {

constexpr std::size_t kIdBytes = std::tuple_size_v<decltype(gcr::DiskId::v)>;

void read_track(IFile& file, proto::FileOffset at, std::span<std::byte> into) {
    while (!into.empty()) {
        const std::span<std::byte> sector = into.first(gcr::kSectorDataBytes);
        if (!file.read_prefix_at(at, sector).covers(sector))
            return;
        at += proto::FileSize::of(sector);
        into = into.subspan(sector.size());
    }
}

[[nodiscard]] gcr::DiskId id_of(std::span<const std::byte> disk) noexcept {
    if (gcr::DiskId::kPosition.remaining_in(proto::FileSize::of(disk)) < proto::FileSize{kIdBytes})
        return gcr::DiskId{};
    return gcr::DiskId::load(infra::affine::from(disk, gcr::DiskId::kPosition).first<kIdBytes>());
}

}

SectorMirror::SectorMirror(
    proto::FileSize size,
    const gcr::DiskId& id,
    std::vector<std::byte> sectors
)
    : sectors_(std::move(sectors)),
      synth_(size, id) {}

SectorMirror::SectorMirror(std::vector<std::byte> disk)
    : SectorMirror{
          proto::FileSize::of(std::span<const std::byte>{disk}),
          id_of(disk),
          std::move(disk)
      } {}

SectorMirror SectorMirror::of_file(IFile& file, proto::FileSize size) {
    TASTY_SEAT_BODY(SectorMirror);
    std::array<std::byte, kIdBytes> raw_id{};
    file.read_prefix_at(gcr::DiskId::kPosition, raw_id);
    const gcr::DiskId id = gcr::DiskId::load(raw_id);
    const gcr::SectorMap map = gcr::SectorMap::of_image(size);
    std::vector<std::byte> disk = gcr::SectorMap::kSector.bytes_of(map.sectors())
                                      .zeroed<std::vector<std::byte>>();

    std::array<std::byte, gcr::kSectorBufferBytes> buffer{};
    for (gcr::HalfTrack at{}; gcr::TrackTotal::kSlots1571.holds(at); at = at.next()) {
        if (at.between_tracks())
            continue;
        const std::span<std::byte> track = std::span<std::byte>{buffer}.first(
            gcr::SectorMap::kSector.window_bytes(map.sectors_on(at.full()))
        );
        const proto::FileOffset begin = map.position_of(at.full());
        read_track(file, begin, track);
        std::ranges::copy(track, infra::affine::from(std::span<std::byte>{disk}, begin).begin());
    }
    return SectorMirror{size, id, std::move(disk)};
}

Ex<std::optional<MirrorPiece>> SectorMirror::next() {
    TASTY_SEAT_BODY(SectorMirror);
    if (header_out_)
        return std::optional<MirrorPiece>{};
    if (const auto read = synth_.next_read()) {
        const std::span<const std::byte> from = infra::affine::from_clamped(
            std::span<const std::byte>{sectors_},
            read->at
        );
        const std::span<const std::byte> got = infra::affine::first_clamped(
            from,
            proto::FileSize::of(read->into)
        );
        std::ranges::copy(got, read->into.begin());
        return std::optional<MirrorPiece>{synth_.track()};
    }
    header_out_ = true;
    return std::optional<MirrorPiece>{synth_.header()};
}

}
