// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/capture/bmp_encoder.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

#include "app/picture_row.h"
#include "app/row_bytes.h"
#include "app/types.h"
#include "infra/endian.h"
#include "infra/saturating.h"

namespace mister::app::capture {

namespace {

constexpr std::size_t kFileHeaderBytes = 14;
constexpr std::size_t kInfoHeaderBytes = 40;
constexpr std::size_t kPixelsAt = kFileHeaderBytes + kInfoHeaderBytes;
constexpr std::size_t kChannels = 3;
constexpr RowAlign kBmpRowAlign{4};

struct Put {
    std::span<std::byte> out;
    std::size_t at = 0;

    void u8(std::uint8_t v) noexcept { out[at++] = std::byte{v}; }

    void u16(std::uint16_t v) noexcept {
        infra::store_le(out.subspan(at).first<sizeof v>(), v);
        at += sizeof v;
    }

    void u32(std::uint32_t v) noexcept {
        infra::store_le(out.subspan(at).first<sizeof v>(), v);
        at += sizeof v;
    }

    void u32(PicturePixels width) noexcept {
        width.store_le32(out.subspan(at).first<sizeof(std::uint32_t)>());
        at += sizeof(std::uint32_t);
    }

    void u32(PictureRows rows) noexcept {
        rows.store_le32(out.subspan(at).first<sizeof(std::uint32_t)>());
        at += sizeof(std::uint32_t);
    }
};

[[nodiscard]] constexpr std::uint32_t word_of(std::size_t bytes) noexcept {
    return infra::sat_add(std::uint32_t{0}, bytes);
}

}

std::vector<std::uint8_t> BmpEncoder::encode(
    PictureSize size,
    std::span<const std::uint8_t> rgb
) const {
    TASTY_SEAT_BODY(BmpEncoder);
    constexpr std::uint8_t kMagicB = 'B';
    constexpr std::uint8_t kMagicM = 'M';
    constexpr std::uint16_t kPlanes = 1;
    constexpr std::uint16_t kBitsPerPixel = 24;
    constexpr std::uint32_t kNoCompression = 0;
    constexpr std::uint32_t kPixelsPerMetre = 2835;
    constexpr std::uint32_t kPaletteColours = 0;

    constexpr std::size_t kRgbRed = 0;
    constexpr std::size_t kRgbGreen = 1;
    constexpr std::size_t kRgbBlue = 2;
    constexpr std::size_t kBgrBlue = 0;
    constexpr std::size_t kBgrGreen = 1;
    constexpr std::size_t kBgrRed = 2;
    constexpr std::uint32_t kOneRow = 1;

    const PixelBytes pixel = PixelBytes::of(kChannels);
    const RowBytes in_row = size.stride_bytes(pixel);
    const RowBytes out_row = size.stride_bytes(pixel, kBmpRowAlign);
    if (size.empty() || rgb.size() != rows_span(in_row, size.lines()))
        return {};
    const std::size_t image_bytes = rows_span(out_row, size.lines());
    const std::size_t file_bytes = kPixelsAt + image_bytes;
    if (!std::in_range<std::uint32_t>(file_bytes))
        return {};

    std::vector<std::uint8_t> file(file_bytes, std::uint8_t{});
    Put p{std::as_writable_bytes(std::span{file})};

    p.u8(kMagicB);
    p.u8(kMagicM);
    p.u32(word_of(file_bytes));
    p.u32(std::uint32_t{});
    p.u32(word_of(kPixelsAt));

    p.u32(word_of(kInfoHeaderBytes));
    p.u32(size.pixels());
    p.u32(size.lines());
    p.u16(kPlanes);
    p.u16(kBitsPerPixel);
    p.u32(kNoCompression);
    p.u32(word_of(image_bytes));
    p.u32(kPixelsPerMetre);
    p.u32(kPixelsPerMetre);
    p.u32(kPaletteColours);
    p.u32(kPaletteColours);

    const std::size_t row_len = rows_span(in_row, kOneRow);
    const std::span<std::uint8_t> pixels = std::span{file}.subspan(kPixelsAt);
    for_each_row(size.lines(), [&](PictureRow y) {
        const PictureRow from = y.flipped_in(size.lines());
        const std::span<const std::uint8_t> src = rgb.subspan(rows_span(in_row, from), row_len);
        const std::span<std::uint8_t> dst = pixels.subspan(rows_span(out_row, y), row_len);
        for (std::size_t i = 0; i + kChannels <= row_len; i += kChannels) {
            dst[i + kBgrBlue] = src[i + kRgbBlue];
            dst[i + kBgrGreen] = src[i + kRgbGreen];
            dst[i + kBgrRed] = src[i + kRgbRed];
        }
    });
    return file;
}

}
