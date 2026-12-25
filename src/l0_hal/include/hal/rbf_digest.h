// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "infra/decimal_text.h"
#include "infra/endian.h"
#include "infra/hex_text.h"
#include "infra/parse_int.h"

namespace mister::hal {

class RbfDigest {
public:
    static constexpr std::size_t kBytes = 32;
    static constexpr std::size_t kDigitsPerByte = 2;
    static constexpr std::size_t kTextDigits = kBytes * kDigitsPerByte;

    [[nodiscard]] static constexpr RbfDigest of(
        std::span<const std::uint8_t, kBytes> raw
    ) noexcept {
        RbfDigest d;
        for (std::size_t i = 0; i < kBytes; ++i)
            d.raw_[i] = raw[i];
        return d;
    }

    [[nodiscard]] static constexpr std::optional<RbfDigest> parse_hex(std::string_view s) noexcept {
        if (s.size() != kTextDigits)
            return std::nullopt;
        RbfDigest d;
        for (std::size_t i = 0; i < kBytes; ++i) {
            const auto byte = infra::parse_int<std::uint8_t>(
                s.substr(i * kDigitsPerByte, kDigitsPerByte),
                infra::Radix::Hex
            );
            if (!byte)
                return std::nullopt;
            d.raw_[i] = *byte;
        }
        return d;
    }

    class Text {
    public:
        [[nodiscard]] const char* c_str() const noexcept { return digits_.data(); }

        [[nodiscard]] std::string_view view() const noexcept {
            return {digits_.data(), kTextDigits};
        }

    private:
        friend class RbfDigest;
        std::array<char, kTextDigits + 1> digits_{};
    };

    [[nodiscard]] Text text() const noexcept {
        Text t;
        for (std::size_t i = 0; i < kBytes; ++i) {
            const auto byte = infra::HexText::zero_padded(raw_[i], infra::HexCase::Lower);
            std::string_view(byte.c_str()).copy(&t.digits_[i * kDigitsPerByte], kDigitsPerByte);
        }
        return t;
    }

    struct Prefix {
        std::uint32_t v = 0;

        [[nodiscard]] constexpr infra::DecimalText text() const noexcept {
            return infra::DecimalText{v};
        }

        friend constexpr bool operator==(Prefix, Prefix) = default;
    };

    [[nodiscard]] constexpr Prefix prefix() const noexcept {
        return Prefix{infra::load_be<std::uint32_t>(
            std::span<const std::uint8_t, kBytes>{raw_}.first<sizeof(std::uint32_t)>()
        )};
    }

    friend constexpr bool operator==(const RbfDigest&, const RbfDigest&) = default;

private:
    std::array<std::uint8_t, kBytes> raw_{};
};

}
