// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <tuple>

#include "infra/affine.h"
#include "proto/types.h"

namespace mister::cores {

struct DipSetting;

namespace mra {

using ::mister::infra::affine::operator+;
using ::mister::infra::affine::operator-;
using ::mister::infra::affine::operator*;
using ::mister::infra::affine::operator+=;
using ::mister::infra::affine::operator-=;

struct RomLength;

struct RepeatCount {
    std::uint32_t v = 0;
    using affine_count = RepeatCount;

    [[nodiscard]] static constexpr std::optional<RepeatCount> of_attribute(
        std::int32_t repeat
    ) noexcept {
        if (repeat < 0)
            return std::nullopt;
        return RepeatCount{static_cast<std::uint32_t>(repeat)};
    }

    [[nodiscard]] constexpr bool empty() const noexcept { return v == 0; }

    [[nodiscard]] constexpr RomLength length_of(
        std::span<const std::uint8_t> pattern
    ) const noexcept;
    friend constexpr bool operator==(RepeatCount, RepeatCount) = default;
    friend constexpr auto operator<=>(RepeatCount, RepeatCount) = default;
};

struct UnitCount {
    std::uint32_t v = 0;
    using affine_count = UnitCount;

    [[nodiscard]] constexpr RomLength times(RomLength stride) const noexcept;
    friend constexpr bool operator==(UnitCount, UnitCount) = default;
    friend constexpr auto operator<=>(UnitCount, UnitCount) = default;
};

struct RomLength {
    std::uint32_t v = 0;
    using affine_count = RomLength;

    [[nodiscard]] static constexpr RomLength of(std::span<const std::uint8_t> bytes) noexcept {
        return RomLength{static_cast<std::uint32_t>(bytes.size())};
    }

    [[nodiscard]] static constexpr RomLength of(proto::FileSize size) noexcept {
        return RomLength{static_cast<std::uint32_t>(size.v)};
    }

    [[nodiscard]] static constexpr std::optional<RomLength> of_attribute(
        std::int32_t length
    ) noexcept {
        if (length <= 0)
            return std::nullopt;
        return RomLength{static_cast<std::uint32_t>(length)};
    }

    [[nodiscard]] constexpr bool empty() const noexcept { return v == 0; }

    [[nodiscard]] constexpr RomLength min(RomLength other) const noexcept {
        return RomLength{v < other.v ? v : other.v};
    }

    [[nodiscard]] constexpr std::size_t size() const noexcept { return v; }

    template <class Map>
    [[nodiscard]] constexpr auto resize(Map& map) const {
        return map.resize(v);
    }

    template <class T>
    [[nodiscard]] constexpr std::span<T> phase_in(std::span<T> period) const noexcept {
        return period.subspan(v % period.size());
    }

    [[nodiscard]] constexpr UnitCount units_covering(RomLength unit) const noexcept {
        return UnitCount{infra::affine::div_ceil(v, unit.v)};
    }

    [[nodiscard]] constexpr UnitCount units_within(RomLength unit) const noexcept {
        return UnitCount{v / unit.v};
    }

    [[nodiscard]] constexpr proto::FileSize file_size() const noexcept {
        return proto::FileSize{v};
    }

    friend constexpr bool operator==(RomLength, RomLength) = default;
    friend constexpr auto operator<=>(RomLength, RomLength) = default;
};

constexpr RomLength UnitCount::times(RomLength stride) const noexcept {
    return stride * v;
}

constexpr RomLength RepeatCount::length_of(std::span<const std::uint8_t> pattern) const noexcept {
    return RomLength{static_cast<std::uint32_t>(static_cast<std::uint64_t>(v) * pattern.size())};
}

struct RomOffset {
    std::uint32_t v = 0;
    using affine_count = RomLength;

    [[nodiscard]] static constexpr std::optional<RomOffset> of_attribute(
        std::int32_t offset
    ) noexcept {
        if (offset < 0)
            return std::nullopt;
        return RomOffset{static_cast<std::uint32_t>(offset)};
    }

    [[nodiscard]] constexpr std::optional<RomOffset> read_from(
        proto::FileOffset at
    ) const noexcept {
        if (!proto::FileSize{v}.holds(at))
            return std::nullopt;
        return RomOffset{(at - proto::kFileStart).file_word<std::uint32_t>()};
    }

    [[nodiscard]] constexpr RomLength span_to(RomOffset cap) const noexcept {
        return cap > *this ? cap - *this : RomLength{};
    }

    [[nodiscard]] constexpr RomLength distance_from_origin() const noexcept { return RomLength{v}; }

    [[nodiscard]] constexpr std::optional<RomLength> repeats_within(
        RomOffset cap,
        std::span<const std::uint8_t> pattern,
        RepeatCount repeat
    ) const noexcept {
        const RomLength len = repeat.length_of(pattern);
        if (len > span_to(cap))
            return std::nullopt;
        return len;
    }

    friend constexpr bool operator==(RomOffset, RomOffset) = default;
    friend constexpr auto operator<=>(RomOffset, RomOffset) = default;
};

struct DipWord {
    using Bytes = std::array<std::uint8_t, sizeof(std::uint64_t)>;
    std::uint64_t v = 0;

    template <std::integral I>
    [[nodiscard]] static constexpr DipWord ones(I width) noexcept {
        constexpr int kBits = std::numeric_limits<std::uint64_t>::digits;
        return DipWord{width <= 0 ? 0 : ~std::uint64_t{0} >> (kBits - width)};
    }

    template <std::integral I>
    [[nodiscard]] constexpr DipWord shifted(I by) const noexcept {
        return DipWord{v << by};
    }

    template <std::integral K, std::integral B>
    [[nodiscard]] constexpr DipWord with_byte(K k, B b) const noexcept {
        constexpr unsigned kByteBits = 8;
        return DipWord{
            v | (static_cast<std::uint64_t>(b) << (kByteBits * static_cast<unsigned>(k)))
        };
    }

    [[nodiscard]] constexpr DipWord with(DipSetting setting) const noexcept;

    [[nodiscard]] constexpr DipWord masked(DipWord mask) const noexcept {
        return DipWord{v & mask.v};
    }

    [[nodiscard]] constexpr Bytes le_bytes() const noexcept {
        constexpr std::size_t kByteBits = 8;
        Bytes out{};
        for (std::size_t i = 0; i < out.size(); ++i)
            out[i] = static_cast<std::uint8_t>(v >> (kByteBits * i));
        return out;
    }

    [[nodiscard]] static constexpr DipWord from_le_bytes(
        std::span<const std::uint8_t> raw
    ) noexcept {
        constexpr std::size_t kBytes = std::tuple_size_v<Bytes>;
        DipWord out{};
        for (std::size_t i = 0; i < raw.size() && i < kBytes; ++i)
            out = out.with_byte(i, raw[i]);
        return out;
    }

    friend constexpr bool operator==(DipWord, DipWord) = default;
};
}

}
