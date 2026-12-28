// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/sector_order.h"

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "proto/types.h"
#include "svc/image_field.h"
#include "svc/nib_track.h"

namespace mister::svc {
namespace {

using Bytes = std::span<const std::byte>;
using Order = Woz525Codec::SectorOrder;

[[nodiscard]] unsigned byte_at(Bytes sector, std::size_t at) noexcept {
    return std::to_integer<unsigned>(sector[at]);
}

constexpr TrackSector kKeyHalfBlock{4};

[[nodiscard]] bool is_name_letter(std::byte b) noexcept {
    const char c = std::to_integer<char>(b);
    return c >= 'A' && c <= 'Z';
}

[[nodiscard]] bool is_name_character(std::byte b) noexcept {
    const char c = std::to_integer<char>(b);
    return is_name_letter(b) || (c >= '0' && c <= '9') || c == '.';
}

[[nodiscard]] bool heads_a_volume(Bytes half) noexcept {

    constexpr std::size_t kKindAt = 0x04;
    constexpr std::size_t kNameAt = 0x05;
    constexpr std::size_t kEntryLengthAt = 0x23;
    constexpr std::size_t kEntriesPerBlockAt = 0x24;
    constexpr ImageField<proto::Lba, std::uint16_t, std::endian::little> kBitmapField{
        proto::FileOffset{0x27}
    };
    constexpr ImageField<proto::BlockCount, std::uint16_t, std::endian::little> kBlocksField{
        proto::FileOffset{0x29}
    };
    constexpr unsigned kVolumeHeader = 0xF;
    constexpr unsigned kEntryLength = 0x27;
    constexpr unsigned kEntriesPerBlock = 0x0D;
    constexpr proto::Lba kFirstPastDirectoryKey{3};
    constexpr proto::BlockCount kDiskBlocks = proto::BlockSize{512}.blocks_in(kDosDiskBytes);

    const unsigned kind = byte_at(half, kKindAt);
    const std::size_t length = kind & 0x0Fu;
    if (kind >> 4 != kVolumeHeader || length == 0)
        return false;
    const Bytes name = half.subspan(kNameAt, length);
    if (!is_name_letter(name.front()) || !std::ranges::all_of(name, is_name_character))
        return false;
    if (byte_at(half, kEntryLengthAt) != kEntryLength
        || byte_at(half, kEntriesPerBlockAt) != kEntriesPerBlock)
        return false;
    const proto::Lba bitmap = kBitmapField.read(half);
    const proto::BlockCount blocks = kBlocksField.read(half);
    return blocks == kDiskBlocks
        && bitmap >= kFirstPastDirectoryKey
        && bitmap < proto::Lba{} + blocks;
}

constexpr NibTrack kCatalogTrack{17};
constexpr unsigned kCatalogTrackNumber = 17;

[[nodiscard]] bool is_table_of_contents(Bytes sector) noexcept {
    constexpr std::size_t kCatalogTrackAt = 0x01;
    constexpr std::size_t kCatalogSectorAt = 0x02;
    constexpr std::size_t kReleaseAt = 0x03;
    constexpr std::size_t kTracksAt = 0x34;
    constexpr std::size_t kSectorsAt = 0x35;
    constexpr ImageField<proto::FileSize, std::uint16_t, std::endian::little> kSectorBytesField{
        proto::FileOffset{0x36}
    };
    constexpr unsigned kRelease = 3;
    constexpr unsigned kTracks = 35;
    constexpr unsigned kSectors = 16;
    return byte_at(sector, kCatalogTrackAt) == kCatalogTrackNumber
        && byte_at(sector, kCatalogSectorAt) < kSectors
        && byte_at(sector, kReleaseAt) == kRelease
        && byte_at(sector, kTracksAt) == kTracks
        && byte_at(sector, kSectorsAt) == kSectors
        && kSectorBytesField.read(sector) == kDosSectorBytes;
}

constexpr TrackSector kSecondCatalogSector{14};

[[nodiscard]] bool is_second_catalog_sector(Bytes sector) noexcept {
    constexpr std::size_t kNextTrackAt = 0x01;
    constexpr std::size_t kNextSectorAt = 0x02;
    constexpr unsigned kThirdCatalogSector = 13;
    return byte_at(sector, kNextTrackAt) == kCatalogTrackNumber
        && byte_at(sector, kNextSectorAt) == kThirdCatalogSector;
}

[[nodiscard]] std::optional<Order> order_of_catalog(Bytes track) noexcept {
    const bool in_dos_order = is_second_catalog_sector(kSecondCatalogSector.bytes_in(track));
    const bool in_prodos_order = is_second_catalog_sector(
        kSecondCatalogSector.in_other_order().bytes_in(track)
    );
    if (in_dos_order == in_prodos_order)
        return std::nullopt;
    return in_dos_order ? Order::Dos : Order::ProDos;
}

}

std::optional<Order> order_shown_by(std::span<const std::byte> disk) noexcept {
    if (proto::FileSize::of(disk) != kDosDiskBytes)
        return std::nullopt;
    const Bytes first_track = NibTrack{}.sectors_in(disk);
    if (heads_a_volume(kKeyHalfBlock.bytes_in(first_track)))
        return Order::ProDos;
    const Bytes catalog_track = kCatalogTrack.sectors_in(disk);
    if (is_table_of_contents(TrackSector{}.bytes_in(catalog_track)))
        return order_of_catalog(catalog_track);
    if (heads_a_volume(kKeyHalfBlock.in_other_order().bytes_in(first_track)))
        return Order::Dos;
    return std::nullopt;
}

}
