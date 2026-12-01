// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "infra/hex_text.h"
#include "infra/parse_int.h"

namespace mister::hal {

namespace detail {

void hps_io_hash_is_not_64_hex_digits();
}

class HpsIoHash {
public:
    static constexpr std::size_t kBytes = 32;
    using Raw = std::span<const std::byte, kBytes>;

    static constexpr std::size_t kDigitsPerByte = 2;
    static constexpr std::size_t kTextDigits = kBytes * kDigitsPerByte;

    [[nodiscard]] static consteval HpsIoHash from_hex(std::string_view digits) {
        if (digits.size() != kTextDigits)
            detail::hps_io_hash_is_not_64_hex_digits();
        HpsIoHash h;
        for (std::size_t i = 0; i < kBytes; ++i) {
            const auto byte = infra::parse_int<std::uint8_t>(
                digits.substr(i * kDigitsPerByte, kDigitsPerByte),
                infra::Radix::Hex
            );
            if (!byte)
                detail::hps_io_hash_is_not_64_hex_digits();
            h.raw_[i] = std::byte{*byte};
        }
        return h;
    }

    [[nodiscard]] static constexpr std::optional<HpsIoHash> parse_hex(
        std::string_view digits
    ) noexcept {
        if (digits.size() != kTextDigits)
            return std::nullopt;
        HpsIoHash h;
        for (std::size_t i = 0; i < kBytes; ++i) {
            const auto byte = infra::parse_int<std::uint8_t>(
                digits.substr(i * kDigitsPerByte, kDigitsPerByte),
                infra::Radix::Hex
            );
            if (!byte)
                return std::nullopt;
            h.raw_[i] = std::byte{*byte};
        }
        return h;
    }

    [[nodiscard]] static constexpr HpsIoHash of(Raw raw) noexcept {
        HpsIoHash h;
        for (std::size_t i = 0; i < kBytes; ++i)
            h.raw_[i] = raw[i];
        return h;
    }

    [[nodiscard]] constexpr Raw bytes() const noexcept { return raw_; }

    class Text {
    public:
        [[nodiscard]] const char* c_str() const noexcept { return digits_.data(); }

    private:
        friend class HpsIoHash;
        std::array<char, kTextDigits + 1> digits_{};
    };

    [[nodiscard]] Text text() const noexcept {
        Text t;
        for (std::size_t i = 0; i < kBytes; ++i) {
            const auto byte = infra::HexText::zero_padded(
                std::to_integer<std::uint8_t>(raw_[i]),
                infra::HexCase::Upper
            );
            std::string_view(byte.c_str()).copy(&t.digits_[i * kDigitsPerByte], kDigitsPerByte);
        }
        return t;
    }

    friend constexpr bool operator==(const HpsIoHash&, const HpsIoHash&) = default;

private:
    std::array<std::byte, kBytes> raw_{};
};

}
