// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "infra/hex_text.h"
#include "infra/parse_int.h"

namespace mister::os::connect {

class HexDigit {
public:
    [[nodiscard]] static constexpr std::optional<HexDigit> of(char c) noexcept {
        return infra::digit_value(c, infra::Radix::Hex).transform([](std::uint8_t nibble) {
            return HexDigit{nibble};
        });
    }

    [[nodiscard]] static constexpr std::byte octet(HexDigit hi, HexDigit lo) noexcept {
        return (std::byte{hi.nibble_} << kNibbleBits) | std::byte{lo.nibble_};
    }

    [[nodiscard]] static constexpr char character(HexDigit hi, HexDigit lo) noexcept {
        return std::bit_cast<char>(octet(hi, lo));
    }

private:
    static constexpr int kNibbleBits = 4;

    explicit constexpr HexDigit(std::uint8_t nibble) noexcept : nibble_(nibble) {}

    std::uint8_t nibble_;
};

using SixOctets = std::array<std::uint8_t, 6>;

inline constexpr std::size_t kSixOctetChars = 17;

[[nodiscard]] constexpr std::optional<SixOctets> parse_six_octets(
    std::string_view text,
    char separator
) noexcept {
    constexpr std::size_t kCharsPerOctet = 3;
    if (text.size() != kSixOctetChars)
        return std::nullopt;
    SixOctets out{};
    for (std::size_t i = 0; i < out.size(); ++i) {
        const std::size_t at = i * kCharsPerOctet;
        const auto hi = HexDigit::of(text[at]);
        const auto lo = HexDigit::of(text[at + 1]);
        if (!hi || !lo)
            return std::nullopt;
        if (i + 1 < out.size() && text[at + 2] != separator)
            return std::nullopt;
        out[i] = std::to_integer<std::uint8_t>(HexDigit::octet(*hi, *lo));
    }
    return out;
}

inline void format_six_octets(
    const SixOctets& octets,
    char separator,
    infra::HexCase letter_case,
    std::span<char, kSixOctetChars + 1> out
) noexcept {
    std::size_t at = 0;
    for (std::size_t i = 0; i < octets.size(); ++i) {
        if (i != 0)
            out[at++] = separator;
        const infra::HexText pair = infra::HexText::zero_padded(octets[i], letter_case);
        for (const char c : std::string_view{pair.c_str()})
            out[at++] = c;
    }
    out[at] = '\0';
}

static_assert(HexDigit::of('f') && HexDigit::of('F') && !HexDigit::of('g'));
static_assert(
    parse_six_octets("00:00:00:00:00:00", ':') == SixOctets{}
    && parse_six_octets("aa_BB_0c_dd_ee_ff", '_').has_value()
    && !parse_six_octets("aa-bb-cc-dd-ee-ff", ':')
    && !parse_six_octets("aa:bb:cc:dd:ee:f", ':')
);

}
