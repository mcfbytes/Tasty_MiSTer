// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "infra/index_set.h"
#include "infra/span_cut.h"
#include "proto/types.h"

namespace mister::svc {

inline constexpr proto::FileSize kDosSectorBytes{256};
inline constexpr proto::FileSize kDosTrackBytes{4096};
inline constexpr proto::FileSize kNibSectorBytes{416};
inline constexpr proto::FileSize kNibTrackBytes{6656};

inline constexpr proto::FileSize kDosDiskBytes{143'360};
inline constexpr proto::FileSize kNibImageBytes{232'960};

enum class FileSectorOrder : std::uint8_t {
    Dos,
    ProDos,
};

using DosSectorBytes = std::array<std::byte, kDosSectorBytes.file_word<std::size_t>()>;

struct TrackSector {
    std::uint8_t v = 0;
    static constexpr std::uint8_t kLast = 15;

    [[nodiscard]] constexpr proto::FileSize offset() const noexcept {
        return kDosSectorBytes * std::uint64_t{v};
    }

    template <class B>
    [[nodiscard]] constexpr std::span<B> bytes_in(std::span<B> track) const noexcept {
        return infra::affine::first(infra::affine::from(track, offset()), kDosSectorBytes);
    }

    [[nodiscard]] constexpr std::optional<TrackSector> next() const noexcept {
        if (v >= kLast)
            return std::nullopt;
        return TrackSector{static_cast<std::uint8_t>(v + 1u)};
    }

    [[nodiscard]] constexpr std::byte address() const noexcept { return std::byte{v}; }

    [[nodiscard]] constexpr TrackSector in_other_order() const noexcept {
        if (v == 0 || v >= kLast)
            return *this;
        return TrackSector{static_cast<std::uint8_t>(kLast - v)};
    }

    [[nodiscard]] constexpr TrackSector home_in(FileSectorOrder order) const noexcept {
        return order == FileSectorOrder::ProDos ? in_other_order() : *this;
    }

    friend constexpr bool operator==(TrackSector, TrackSector) = default;
};

using SectorSet = infra::
    IndexSet<TrackSector, kDosTrackBytes.whole_records(kDosSectorBytes), std::uint16_t>;

inline constexpr proto::FileSize kTrackBlockBytes{512};
inline constexpr std::size_t kTrackBlocks = kNibTrackBytes.whole_records(kTrackBlockBytes);

struct TrackBlock {
    std::uint8_t v = 0;

    [[nodiscard]] static constexpr std::optional<TrackBlock> landing(
        proto::FileSize into,
        std::span<const std::byte> bytes
    ) noexcept {
        if (proto::FileSize::of(bytes) != kTrackBlockBytes)
            return std::nullopt;
        if (into >= kNibTrackBytes || !into.bytes_past_whole(kTrackBlockBytes).empty())
            return std::nullopt;
        return TrackBlock{static_cast<std::uint8_t>(into.whole_records(kTrackBlockBytes))};
    }

    friend constexpr bool operator==(TrackBlock, TrackBlock) = default;
};

using TrackBlocks = infra::IndexSet<TrackBlock, kTrackBlocks, std::uint16_t>;

struct NibTrack {
    std::uint8_t v = 0;

    [[nodiscard]] static constexpr std::optional<NibTrack> holding(proto::FileOffset at) noexcept {
        if (!kNibImageBytes.holds(at))
            return std::nullopt;
        return NibTrack{
            static_cast<std::uint8_t>((at - proto::kFileStart).whole_records(kNibTrackBytes))
        };
    }

    [[nodiscard]] constexpr std::optional<NibTrack> next() const noexcept {
        return holding(image_start() + kNibTrackBytes);
    }

    [[nodiscard]] constexpr proto::FileOffset image_start() const noexcept {
        return proto::kFileStart + kNibTrackBytes * std::uint64_t{v};
    }

    [[nodiscard]] constexpr proto::FileOffset source_start() const noexcept {
        return proto::kFileStart + kDosTrackBytes * std::uint64_t{v};
    }

    [[nodiscard]] constexpr std::byte address() const noexcept { return std::byte{v}; }

    template <class B>
    [[nodiscard]] constexpr std::span<B> nibbles_in(std::span<B> image) const noexcept {
        return infra::affine::first(infra::affine::from(image, image_start()), kNibTrackBytes);
    }

    template <class B>
    [[nodiscard]] constexpr std::span<B> sectors_in(std::span<B> disk) const noexcept {
        return infra::affine::first(infra::affine::from(disk, source_start()), kDosTrackBytes);
    }

    friend constexpr bool operator==(NibTrack, NibTrack) = default;
};

}
