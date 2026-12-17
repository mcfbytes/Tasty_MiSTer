// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "infra/byte_count.h"
#include "infra/run.h"
#include "proto/block_geometry.h"
#include "proto/image_space.h"
#include "proto/track_shape.h"
#include "proto/types.h"

namespace mister::proto {

struct ResidentBytes {
    std::uint32_t v = 0;

    [[nodiscard]] static constexpr ResidentBytes of(std::size_t got) noexcept {
        return ResidentBytes{static_cast<std::uint32_t>(got)};
    }

    [[nodiscard]] static constexpr ResidentBytes of(infra::ByteCount got) noexcept {
        return of(got.size());
    }

    [[nodiscard]] static constexpr ResidentBytes staging() noexcept {
        return ResidentBytes{kBlockStagingBytes};
    }

    [[nodiscard]] constexpr bool empty() const noexcept { return v == 0; }

    [[nodiscard]] constexpr std::span<const std::uint8_t> prefix_of(
        std::span<const std::uint8_t> arena
    ) const noexcept {
        return v <= arena.size() ? arena.first(v) : std::span<const std::uint8_t>{};
    }

    friend constexpr bool operator==(ResidentBytes, ResidentBytes) = default;
    friend constexpr auto operator<=>(ResidentBytes, ResidentBytes) = default;
};

struct ResidentWindow {
    enum class Source : std::uint8_t { Image, Substitute };

    struct Ask {
        infra::affine::Run<Lba> run{};
        std::optional<BlockSize> geometry{};
    };

    static_assert(
        sizeof(Ask) == sizeof(infra::affine::Run<Lba>) + sizeof(std::optional<BlockSize>)
    );

    struct Hit {
        enum class Is : std::uint8_t { Miss, Image, Substitute };
        Is is = Is::Miss;
        std::span<const std::uint8_t> bytes{};
        std::optional<Lba> read_ahead{};
    };

    Lba base{};
    BlockSize block_size{};
    ResidentBytes valid{};
    Source source = Source::Image;
    ImageSpace space = ImageSpace::Bytes;
    BlockCount units{};

    [[nodiscard]] static constexpr ResidentWindow image(
        Lba base,
        BlockSize geometry,
        ResidentBytes valid
    ) noexcept {
        return ResidentWindow{
            .base = base,
            .block_size = geometry,
            .valid = valid,
            .source = Source::Image
        };
    }

    [[nodiscard]] static constexpr ResidentWindow track(
        const TrackShape::Ask& ask,
        BlockSize unit,
        ResidentBytes valid
    ) noexcept {
        return ResidentWindow{
            .base = ask.word,
            .block_size = unit,
            .valid = valid,
            .source = Source::Image,
            .space = ImageSpace::Track,
            .units = ask.units
        };
    }

    [[nodiscard]] static constexpr ResidentWindow substitute() noexcept {
        return ResidentWindow{.source = Source::Substitute};
    }

    [[nodiscard]] constexpr bool covers(const Ask& ask, BlockCount capacity) const noexcept {
        return ask.run.start >= base
            && ask.run.len <= capacity
            && (ask.run.start - base) <= (capacity - ask.run.len);
    }

    [[nodiscard]] Hit hit(const Ask& ask, std::span<const std::uint8_t> bytes) const noexcept {
        if (source == Source::Substitute) {
            return Hit{.is = Hit::Is::Substitute};
        }
        if (valid.empty() || space != ImageSpace::Bytes)
            return Hit{};
        if (ask.geometry && *ask.geometry != block_size)
            return Hit{};
        const BlockCount capacity = block_size.blocks_in(FileSize{kBlockStagingBytes});
        if (!covers(ask, capacity))
            return Hit{};
        const infra::ByteCount offset = block_size.window_count(ask.run.start - base);
        const infra::ByteCount length = block_size.window_count(ask.run.len);
        if (!(offset + length).fits_in(bytes))
            return Hit{};
        const Lba next = ask.run.start + ask.run.len;
        const bool at_end = (next - base) == capacity;
        return Hit{
            .is = Hit::Is::Image,
            .bytes = length.first_in(offset.past_in(bytes)),
            .read_ahead = at_end ? std::optional<Lba>{next} : std::nullopt
        };
    }

    [[nodiscard]] Hit track_hit(
        const TrackShape::Ask& ask,
        std::span<const std::uint8_t> bytes
    ) const noexcept {
        if (source == Source::Substitute) {
            return Hit{.is = Hit::Is::Substitute};
        }
        if (valid.empty() || space != ImageSpace::Track)
            return Hit{};
        const std::span<const std::uint8_t> reply = valid.prefix_of(bytes);
        if (ask != TrackShape::Ask{base, units} || reply.empty())
            return Hit{};
        return Hit{.is = Hit::Is::Image, .bytes = reply};
    }
};

}
