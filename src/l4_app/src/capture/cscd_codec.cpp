// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/capture/cscd_codec.h"
#include "infra/span_cut.h"

#include <lzo/lzo1x.h>

#include <array>
#include <cerrno>
#include <cstring>
#include <optional>
#include <span>
#include <utility>

#include "infra/byte_view.h"
#include "infra/prelude.h"

namespace mister::app::capture {

namespace {

constexpr std::size_t dup_cap(std::size_t n) noexcept {
    constexpr std::size_t kDupRatio = 64;
    constexpr std::size_t kDupFloor = 256;
    return n / kDupRatio + kDupFloor;
}

constexpr std::size_t kWorkBytes = LZO1X_1_MEM_COMPRESS;

std::optional<std::size_t> lzo_pack(
    std::span<const std::byte> src,
    std::span<std::byte> dst,
    std::span<std::byte> work
) noexcept {
    lzo_uint n = 0;
    if (lzo1x_1_compress(
            infra::byte_cast<const std::uint8_t>(src).data(),
            src.size(),
            infra::byte_cast<std::uint8_t>(dst).data(),
            &n,
            work.data()
        )
        != LZO_E_OK)
        return std::nullopt;
    return n;
}

std::span<const std::byte> pack(
    std::span<const std::byte> src,
    bool key,
    std::size_t bound,
    std::span<std::byte> out,
    std::span<std::byte> work
) noexcept {
    if (out.size() < bound)
        return {};
    out[0] = key ? CscdCodec::kKeyBit : std::byte{0};
    out[1] = std::byte{0};
    const auto n = lzo_pack(src, out.subspan(CscdCodec::kHeadBytes), work);
    return n ? out.first(CscdCodec::kHeadBytes + *n) : std::span<std::byte>{};
}

}

Ex<void> CscdCodec::begin_(PictureSize size) noexcept {
    TASTY_SEAT_BODY(CscdCodec);
    if (lzo_init() != LZO_E_OK)
        return std::unexpected(Error{Errc::slot_range, ERR_SITE(), 0});
    const std::size_t pic = picture_bytes(size);
    const std::array<std::pair<os::AnonMapping*, std::size_t>, 4> planes{
        {{&prev_, pic}, {&delta_, pic}, {&work_, kWorkBytes}, {&dup_, dup_cap(pic)}}
    };
    for (const auto& [plane, bytes] : planes) {
        if (auto r = plane->resize(bytes); !r) {
            end();
            return r;
        }
    }
    size_ = size;

    const auto n = lzo_pack(prev_.view(), delta_.view(), work_.view());
    if (!n || kHeadBytes + *n > dup_cap(pic)) {
        end();
        return std::unexpected(Error{Errc::slot_range, ERR_SITE(), 0});
    }
    const std::span<std::byte> dup = dup_.view();
    dup[0] = std::byte{0};
    dup[1] = std::byte{0};
    std::memcpy(dup.data() + kHeadBytes, delta_.data(), *n);
    std::memset(delta_.data(), 0, *n);
    dup_len_ = kHeadBytes + *n;
    return {};
}

void CscdCodec::end() noexcept {
    TASTY_SEAT_BODY(CscdCodec);
    prev_.release();
    delta_.release();
    work_.release();
    dup_.release();
    dup_len_ = 0;
    size_ = PictureSize{};
}

std::span<const std::byte> CscdCodec::dup() noexcept {
    TASTY_SEAT_BODY(CscdCodec);
    return dup_.view().first(dup_len_);
}

IFrameCodec::Encoded CscdCodec::encode(
    RgbRows rgb,
    bool key,
    std::span<std::byte> out,
    const FrameBudget&
) noexcept {
    TASTY_SEAT_BODY(CscdCodec);
    const PicturePixels width = size_.width;
    if (size_.empty()
        || !rgb.covers(rgb_row_of(width), size_.rows)
        || out.size() < payload_bound(size_))
        return {};
    const RowBytes row{row_bytes(width)};
    const RowBytes line = rgb_row_of(width);
    const PictureRows height = size_.rows;
    auto* const prev_bytes = infra::byte_cast<std::uint8_t>(prev_.view()).data();
    auto* const delta_bytes = infra::byte_cast<std::uint8_t>(delta_.view()).data();
    for_each_row(height, [&](PictureRow y) {
        const auto* s = infra::byte_cast<const std::uint8_t>(
                            infra::affine::first(rgb.from_row(y), line)
        )
                            .data();
        const std::size_t at = row_start(row, y.flipped_in(height));
        auto* p = prev_bytes + at;
        auto* d = delta_bytes + at;
        std::size_t px = 0;
        for (PicturePixels x{}; x < width; x += PicturePixels{1}) {
            const std::uint8_t b = s[px + 2], g = s[px + 1], r = s[px];
            d[px] = static_cast<std::uint8_t>(b - p[px]);
            d[px + 1] = static_cast<std::uint8_t>(g - p[px + 1]);
            d[px + 2] = static_cast<std::uint8_t>(r - p[px + 2]);
            p[px] = b;
            p[px + 1] = g;
            p[px + 2] = r;
            px += kRgbPixelBytes;
        }
    });
    const std::span<const std::byte> picture = key ? prev_.view() : delta_.view();
    return Encoded{pack(picture, key, payload_bound(size_), out, work_.view()), Search{}};
}

std::span<const std::byte> CscdCodec::rekey(std::span<std::byte> out) noexcept {
    TASTY_SEAT_BODY(CscdCodec);
    if (size_.empty())
        return {};
    return pack(prev_.view(), true, payload_bound(size_), out, work_.view());
}

}
