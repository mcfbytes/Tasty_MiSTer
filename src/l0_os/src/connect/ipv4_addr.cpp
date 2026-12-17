// SPDX-License-Identifier: GPL-3.0-or-later
#include "os/connect/ipv4_addr.h"

#include <array>
#include <cstddef>
#include <string_view>

#include "infra/decimal_text.h"
#include "infra/prelude.h"

namespace mister::os::connect {
namespace {

constexpr char kSep = '.';
constexpr char kZero = '0';
constexpr char kNine = '9';

}

Ex<Ipv4Addr> Ipv4Addr::parse(std::string_view text) noexcept {
    constexpr unsigned kRadix = 10;
    constexpr unsigned kMaxOctet = 255;
    constexpr std::size_t kMaxDigitsPerOctet = 3;
    if (text.size() > kMaxTextChars)
        return std::unexpected(infra::refused(Errc::bad_format));
    Ipv4Addr out;
    std::size_t octet = 0;
    std::size_t digits = 0;
    unsigned value = 0;
    for (const char c : text) {
        if (c == kSep) {
            if (digits == 0 || octet + 1 >= kOctets)
                return std::unexpected(infra::refused(Errc::bad_format));
            out.octets_[octet++] = static_cast<std::uint8_t>(value);
            value = 0;
            digits = 0;
            continue;
        }
        if (c < kZero || c > kNine)
            return std::unexpected(infra::refused(Errc::bad_format));
        if (digits == kMaxDigitsPerOctet)
            return std::unexpected(infra::refused(Errc::bad_format));
        value = value * kRadix + static_cast<unsigned>(c - kZero);
        if (value > kMaxOctet)
            return std::unexpected(infra::refused(Errc::bad_format));
        ++digits;
    }
    if (digits == 0 || octet + 1 != kOctets)
        return std::unexpected(infra::refused(Errc::bad_format));
    out.octets_[octet] = static_cast<std::uint8_t>(value);
    return out;
}

bool Ipv4Addr::is_link_local() const noexcept {
    return octets_[0] == kLinkLocalFirst && octets_[1] == kLinkLocalSecond;
}

bool Ipv4Addr::is_private() const noexcept {

    struct Block {
        std::byte first;
        std::byte second;
        std::byte second_mask;
    };

    static constexpr std::array<Block, 4> kBlocks{{
        {.first = std::byte{10}, .second = std::byte{0}, .second_mask = std::byte{0x00}},
        {.first = std::byte{172}, .second = std::byte{16}, .second_mask = std::byte{0xF0}},
        {.first = std::byte{192}, .second = std::byte{168}, .second_mask = std::byte{0xFF}},
        {.first = std::byte{100}, .second = std::byte{64}, .second_mask = std::byte{0xC0}},
    }};
    if (is_link_local())
        return true;
    const std::byte first{octets_[0]};
    const std::byte second{octets_[1]};
    for (const Block& b : kBlocks)
        if (first == b.first && (second & b.second_mask) == b.second)
            return true;
    return false;
}

Ipv4Addr::Text Ipv4Addr::text() const noexcept {
    Text out;
    std::size_t at = 0;
    for (std::size_t i = 0; i < kOctets; ++i) {
        if (i != 0)
            out.text_[at++] = kSep;
        const infra::DecimalText digits{octets_[i]};
        for (const char c : digits.view())
            out.text_[at++] = c;
    }
    out.text_[at] = '\0';
    out.length_ = at;
    return out;
}

}
