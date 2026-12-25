// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>

#include "hal/types.h"
#include "infra/xthread/telemetry.h"
#include "infra/endian.h"
#include "infra/prelude.h"
#include "infra/seat.h"

namespace mister::svc::video {

struct PictureEdges {
    hal::LinkWord left{};
    hal::LinkWord right{};
    hal::LinkWord top{};
    hal::LinkWord bottom{};

    static constexpr std::size_t kWords = 4;

    [[nodiscard]] constexpr std::array<hal::LinkWord, kWords> words() const noexcept {
        return {left, right, top, bottom};
    }

    friend constexpr bool operator==(PictureEdges, PictureEdges) = default;
};

struct PlaceMode {
    std::uint32_t v = 0;

    [[nodiscard]] static constexpr PlaceMode of(
        hal::LinkWord hsize,
        hal::LinkWord vsize,
        std::uint8_t resolution
    ) noexcept {
        constexpr unsigned kVsizeShift = 12;
        constexpr unsigned kResolutionShift = 24;
        return PlaceMode{
            hsize.decoded(std::identity{})
            | (std::uint32_t{vsize.decoded(std::identity{})} << kVsizeShift)
            | (std::uint32_t{resolution} << kResolutionShift)
        };
    }

    [[nodiscard]] static constexpr PlaceMode load_le(
        std::span<const std::byte, sizeof(v)> from
    ) noexcept {
        return PlaceMode{infra::load_le<std::uint32_t>(from)};
    }

    constexpr void store_le(std::span<std::byte, sizeof(v)> into) const noexcept {
        infra::store_le<std::uint32_t>(into, v);
    }

    [[nodiscard]] constexpr bool empty() const noexcept { return v == 0; }

    friend constexpr bool operator==(PlaceMode, PlaceMode) = default;
};

struct PlaceReport {
    enum class Word : std::uint8_t { Status, Hsize, Vsize, Left, Right, Top, Bottom, kCount };
    static constexpr std::size_t kWords = infra::ordinal(Word::kCount);
    std::array<hal::LinkWord, kWords> w{};

    [[nodiscard]] constexpr hal::LinkWord at(Word word) const noexcept {
        return w[infra::ordinal(word)];
    }

    [[nodiscard]] constexpr hal::LinkWord status() const noexcept { return at(Word::Status); }

    [[nodiscard]] constexpr bool measured() const noexcept {
        constexpr hal::LinkWord kMeasured{0x8000};
        return status().intersects(kMeasured);
    }

    [[nodiscard]] constexpr PlaceMode mode() const noexcept {
        return PlaceMode::of(at(Word::Hsize), at(Word::Vsize), status().low_byte());
    }

    [[nodiscard]] constexpr PictureEdges edges() const noexcept {
        return {
            .left = at(Word::Left),
            .right = at(Word::Right),
            .top = at(Word::Top),
            .bottom = at(Word::Bottom)
        };
    }

    friend constexpr bool operator==(const PlaceReport&, const PlaceReport&) = default;
};

using PlaceReportCell = xthread::Telemetry<PlaceReport, SeatTag::RT>;

class PicturePlaces {
    TASTY_SEAT_EXEMPT(component);

public:
    static constexpr std::size_t kRecords = 64;
    static constexpr std::size_t kRecordBytes = 16;
    using Blob = std::array<std::byte, kRecords * kRecordBytes>;

    [[nodiscard]] static PicturePlaces decode(std::span<const std::byte> file) noexcept;
    [[nodiscard]] Blob encode() const noexcept;

    [[nodiscard]] std::optional<PictureEdges> find(PlaceMode mode) const noexcept;

    [[nodiscard]] bool store(PlaceMode mode, PictureEdges edges) noexcept;

private:
    struct Record {
        PlaceMode mode{};
        PictureEdges edges{};
        std::uint32_t reserved = 0;
    };

    std::array<Record, kRecords> records_{};
};

}
