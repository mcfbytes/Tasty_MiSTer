// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/trd_image.h"

#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <utility>

#include "infra/span_cut.h"
#include "svc/raw_disk_image.h"

namespace mister::svc {

Ex<std::unique_ptr<IDiskImage>> TrdImage::open(
    std::unique_ptr<IFile> file,
    FileSize size,
    trd::Container container
) {
    TASTY_SEAT_BODY(TrdImage);
    if (file == nullptr)
        return std::unexpected(Error{Errc::contract, ERR_SITE(), 0});
    if (size > trd::kMostContainerBytes)
        return std::unexpected(size.refusal(Errc::bad_format, ERR_SITE()));
    RawDiskImage source{std::move(file), size, false};
    const Ex<std::vector<std::byte>> bytes = read_whole(source);
    if (!bytes)
        return std::unexpected(bytes.error());
    return std::unique_ptr<IDiskImage>(new TrdImage(trd::to_trd(*bytes, container)));
}

TrdImage::TrdImage(std::vector<std::byte> image) noexcept : image_(std::move(image)) {}

FileSize TrdImage::size() const noexcept {
    TASTY_SEAT_BODY(TrdImage);
    return FileSize::of(std::span<const std::byte>{image_});
}

bool TrdImage::writable() const noexcept {
    TASTY_SEAT_BODY(TrdImage);
    return false;
}

Ex<infra::ByteCount> TrdImage::read_at(proto::FileOffset at, std::span<std::byte> dst) {
    TASTY_SEAT_BODY(TrdImage);
    const auto held = infra::ByteCount{dst.size()}.first_in(
        infra::affine::from_clamped(std::span<const std::byte>{image_}, at)
    );
    std::ranges::copy(held, dst.begin());
    return infra::ByteCount{held.size()};
}

Ex<infra::ByteCount> TrdImage::write_at(proto::FileOffset, std::span<const std::byte>) {
    TASTY_SEAT_BODY(TrdImage);
    return std::unexpected(Error{Errc::io, ERR_SITE(), static_cast<std::uint32_t>(EROFS)});
}

}
