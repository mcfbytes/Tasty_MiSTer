// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <compare>
#include <cstdint>
#include <span>

#include "infra/affine.h"
#include "infra/endian.h"
#include "infra/span_cut.h"
#include "proto/types.h"

namespace mister::cores {

namespace snes {

using ::mister::infra::affine::operator+;
using ::mister::infra::affine::operator-;
using ::mister::infra::affine::operator*;
using ::mister::infra::affine::operator+=;
using ::mister::infra::affine::operator-=;

struct HeaderLen {
    std::uint32_t v = 0;
    using affine_count = HeaderLen;

    [[nodiscard]] static constexpr HeaderLen of(std::span<const std::uint8_t> bytes) noexcept {
        return HeaderLen{static_cast<std::uint32_t>(bytes.size())};
    }

    friend constexpr bool operator==(HeaderLen, HeaderLen) = default;
    friend constexpr auto operator<=>(HeaderLen, HeaderLen) = default;
};

struct ResetVector {
    std::uint16_t v = 0;

    [[nodiscard]] constexpr HeaderLen bank_offset() const noexcept {
        constexpr std::uint32_t kBankOffset = 0x7fff;
        return HeaderLen{v & kBankOffset};
    }

    friend constexpr bool operator==(ResetVector, ResetVector) = default;
    friend constexpr auto operator<=>(ResetVector, ResetVector) = default;
};

struct HeaderAddr {
    std::uint32_t v = 0;
    using affine_count = HeaderLen;

    [[nodiscard]] constexpr std::span<const std::uint8_t> slice(
        std::span<const std::uint8_t> window,
        HeaderAddr base,
        HeaderLen len
    ) const noexcept {
        if (v < base.v || v - base.v >= window.size())
            return {};
        return infra::affine::first_clamped(window.subspan(v - base.v), len);
    }

    [[nodiscard]] constexpr proto::FileSize before() const noexcept { return proto::FileSize{v}; }

    [[nodiscard]] constexpr HeaderAddr bank_start() const noexcept {
        constexpr std::uint32_t kBankOffset = 0x7fff;
        return HeaderAddr{v & ~kBankOffset};
    }

    [[nodiscard]] constexpr HeaderAddr reset_op(ResetVector vector) const noexcept {
        return bank_start() + vector.bank_offset();
    }

    constexpr void store_le32(std::span<std::uint8_t, sizeof(std::uint32_t)> dst) const noexcept {
        infra::store_le<std::uint32_t>(dst, v);
    }

    friend constexpr bool operator==(HeaderAddr, HeaderAddr) = default;
    friend constexpr auto operator<=>(HeaderAddr, HeaderAddr) = default;
};

struct HeaderScore {
    std::int32_t v = 0;
    using affine_count = HeaderScore;

    [[nodiscard]] constexpr HeaderScore clamped() const noexcept {
        return v < 0 ? HeaderScore{} : *this;
    }

    [[nodiscard]] constexpr bool scored() const noexcept { return v != 0; }

    friend constexpr bool operator==(HeaderScore, HeaderScore) = default;
    friend constexpr auto operator<=>(HeaderScore, HeaderScore) = default;
};

}

}
