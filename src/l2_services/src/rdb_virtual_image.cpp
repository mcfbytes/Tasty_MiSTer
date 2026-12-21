// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/rdb_virtual_image.h"

#include <algorithm>
#include <cstddef>
#include <memory>
#include <span>
#include <utility>

#include "infra/span_cut.h"

namespace mister::svc {

std::unique_ptr<IDiskImage> RdbVirtualImage::wrap(
    std::unique_ptr<IDiskImage> inner,
    proto::BlockCount header,
    const DiskGeometry& drive,
    RdbUnit unit
) {
    TASTY_SEAT_BODY(RdbVirtualImage);
    return std::unique_ptr<IDiskImage>{new RdbVirtualImage(std::move(inner), header, drive, unit)};
}

bool RdbVirtualImage::in_header(proto::FileOffset at) const noexcept {
    return at < proto::kFileStart + DiskGeometry::kSector.bytes_of(header_);
}

proto::FileOffset RdbVirtualImage::inner_at(proto::FileOffset at) const noexcept {
    return at - DiskGeometry::kSector.bytes_of(header_);
}

FileSize RdbVirtualImage::size() const noexcept {
    TASTY_SEAT_BODY(RdbVirtualImage);
    return inner_->size() + DiskGeometry::kSector.bytes_of(header_);
}

bool RdbVirtualImage::writable() const noexcept {
    TASTY_SEAT_BODY(RdbVirtualImage);
    return inner_->writable();
}

Ex<infra::ByteCount> RdbVirtualImage::read_at(proto::FileOffset at, std::span<std::byte> dst) {
    TASTY_SEAT_BODY(RdbVirtualImage);
    if (!in_header(at))
        return inner_->read_at(inner_at(at), dst);

    proto::Lba sector = proto::Lba{} + DiskGeometry::kSector.blocks_in(at - proto::kFileStart);
    proto::FileSize skip = at - DiskGeometry::kSector.position_of(sector);
    for (std::span<std::byte> out = dst; !out.empty(); sector += proto::BlockCount{1}) {
        const RdbSector bytes = virtual_rdb_sector(drive_, unit_, sector);
        const std::span<const std::byte> rest = infra::affine::from(
            std::span<const std::byte>{bytes},
            skip
        );
        const std::span<const std::byte> part = rest.first(std::min(rest.size(), out.size()));
        std::ranges::copy(part, out.begin());
        out = out.subspan(part.size());
        skip = {};
    }
    return infra::ByteCount{dst.size()};
}

Ex<infra::ByteCount> RdbVirtualImage::write_at(
    proto::FileOffset at,
    std::span<const std::byte> src
) {
    TASTY_SEAT_BODY(RdbVirtualImage);
    if (in_header(at))
        return infra::ByteCount{src.size()};
    return inner_->write_at(inner_at(at), src);
}

}
