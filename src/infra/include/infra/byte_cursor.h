// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <type_traits>

#include "infra/affine.h"
#include "infra/byte_count.h"
#include "infra/byte_offset.h"
#include "infra/byte_view.h"
#include "infra/endian.h"
#include "infra/seat.h"
#include "infra/span_cut.h"

namespace mister::infra {

enum class PastEnd : std::uint8_t {
    Precondition,
    Clamp,
    CountAndDrop,
};

template <ByteLike B, PastEnd Rule>
    requires(!std::is_const_v<B>)
class ByteCursor {
    TASTY_SEAT_EXEMPT(component);

public:
    explicit constexpr ByteCursor(std::span<B> out) noexcept : out_(out) {}

    constexpr void put(B b) noexcept {
        const std::array<B, 1> one{b};
        put(std::span<const B>{one});
    }

    constexpr void put(std::span<const B> bytes) noexcept {
        const ByteCount n{bytes.size()};
        std::ranges::copy(affine::first(bytes, stored_(n)), rest_().begin());
        at_ += advanced_(n);
    }

    constexpr void fill(B value, ByteCount count) noexcept {
        std::ranges::fill(affine::first(rest_(), stored_(count)), value);
        at_ += advanced_(count);
    }

    template <std::integral W>
        requires(!std::same_as<W, bool>)
    constexpr void put_le(W v) noexcept {
        std::array<B, sizeof(W)> raw{};
        store_le<W>(std::span<B, sizeof(W)>{raw}, v);
        put(std::span<const B>{raw});
    }

    template <std::integral W>
        requires(!std::same_as<W, bool>)
    constexpr void put_be(W v) noexcept {
        std::array<B, sizeof(W)> raw{};
        store_be<W>(std::span<B, sizeof(W)>{raw}, v);
        put(std::span<const B>{raw});
    }

    template <std::integral W>
        requires(!std::same_as<W, bool>)
    void put_be_run(std::span<const W> words) noexcept {
        if constexpr (Rule == PastEnd::Precondition) {
            const ByteCount n{words.size_bytes()};
            store_be_run(words, affine::first(rest_(), n));
            at_ += n;
        } else {
            for (const W w : words)
                put_be(w);
        }
    }

    template <std::size_t N>
        requires(Rule == PastEnd::Precondition)
    [[nodiscard]] constexpr std::span<B, N> next() noexcept {
        const std::span<B, N> field = rest_().template first<N>();
        at_ += ByteCount{N};
        return field;
    }

    [[nodiscard]] constexpr ByteOffset at() const noexcept { return at_; }

    [[nodiscard]] constexpr ByteCount written() const noexcept { return at_ - ByteOffset{}; }

    [[nodiscard]] constexpr ByteCount room() const noexcept {
        const ByteOffset end = ByteOffset{} + ByteCount{out_.size()};
        return at_ < end ? end - at_ : ByteCount{};
    }

private:
    [[nodiscard]] constexpr std::span<B> rest_() const noexcept {
        return affine::from_clamped(out_, at_);
    }

    [[nodiscard]] constexpr ByteCount stored_(ByteCount n) const noexcept {
        if constexpr (Rule == PastEnd::Precondition) {
            return n;
        } else {
            return std::min(n, room());
        }
    }

    [[nodiscard]] constexpr ByteCount advanced_(ByteCount n) const noexcept {
        if constexpr (Rule == PastEnd::Clamp) {
            return std::min(n, room());
        } else {
            return n;
        }
    }

    std::span<B> out_;
    ByteOffset at_{};
};

template <std::integral W, std::endian Order, ByteLike B>
    requires(!std::same_as<W, bool> && (Order == std::endian::little || Order == std::endian::big))
[[nodiscard]] constexpr std::optional<W> load_at(std::span<B> bytes, ByteOffset at) noexcept {
    if (!affine::fits(at, ByteCount{sizeof(W)}, ByteCount{bytes.size()}))
        return std::nullopt;
    const std::span<B, sizeof(W)> word = affine::from(bytes, at).template first<sizeof(W)>();
    if constexpr (Order == std::endian::little) {
        return load_le<W>(word);
    } else {
        return load_be<W>(word);
    }
}

}
