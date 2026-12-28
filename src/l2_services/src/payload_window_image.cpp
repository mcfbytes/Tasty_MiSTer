// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/payload_window_image.h"

#include <cstddef>
#include <memory>
#include <span>
#include <utility>

#include "infra/span_cut.h"

namespace mister::svc {

PayloadWindowImage::PayloadWindowImage(
    std::unique_ptr<IDiskImage> file,
    proto::FileOffset payload,
    proto::FileSize extent
) noexcept
    : file_(std::move(file)),
      payload_(payload),
      extent_(extent) {}

FileSize PayloadWindowImage::size() const noexcept {
    TASTY_SEAT_BODY(PayloadWindowImage);
    return extent_;
}

bool PayloadWindowImage::writable() const noexcept {
    TASTY_SEAT_BODY(PayloadWindowImage);
    return file_->writable();
}

Ex<infra::ByteCount> PayloadWindowImage::read_at(proto::FileOffset at, std::span<std::byte> dst) {
    TASTY_SEAT_BODY(PayloadWindowImage);
    if (!extent_.holds(at))
        return infra::ByteCount{};
    const proto::FileSize into = at - proto::kFileStart;
    return file_->read_at(payload_ + into, infra::affine::first_clamped(dst, extent_ - into));
}

Ex<infra::ByteCount> PayloadWindowImage::write_at(
    proto::FileOffset at,
    std::span<const std::byte> src
) {
    TASTY_SEAT_BODY(PayloadWindowImage);

    if (extent_.clamp_write(at, src.size()) != src.size())
        return std::unexpected(proto::FileSize::of(src).refusal(Errc::short_write, ERR_SITE()));
    return file_->write_at(payload_ + (at - proto::kFileStart), src);
}

}
