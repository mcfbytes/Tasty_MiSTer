// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <string_view>

#include "infra/byte_count.h"
#include "infra/byte_offset.h"
#include "infra/inplace_vector.h"
#include "infra/seat.h"

namespace mister::infra {

namespace detail {

struct Utf8Lead {
    char8_t first;
    char8_t last;
    char8_t second_first;
    char8_t second_last;
    ByteCount length;
};

inline constexpr char8_t kUtf8TailFirst = 0x80;
inline constexpr char8_t kUtf8TailLast = 0xBF;

inline constexpr std::array<Utf8Lead, 9> kUtf8Leads{{
    {0x00, 0x7F, 0x80, 0xBF, ByteCount{1}},
    {0xC2, 0xDF, 0x80, 0xBF, ByteCount{2}},
    {0xE0, 0xE0, 0xA0, 0xBF, ByteCount{3}},
    {0xE1, 0xEC, 0x80, 0xBF, ByteCount{3}},
    {0xED, 0xED, 0x80, 0x9F, ByteCount{3}},
    {0xEE, 0xEF, 0x80, 0xBF, ByteCount{3}},
    {0xF0, 0xF0, 0x90, 0xBF, ByteCount{4}},
    {0xF1, 0xF3, 0x80, 0xBF, ByteCount{4}},
    {0xF4, 0xF4, 0x80, 0x8F, ByteCount{4}},
}};

}

[[nodiscard]] constexpr std::optional<std::string_view> utf8_head(std::string_view s) noexcept {
    if (s.empty())
        return std::string_view{};
    const auto lead = static_cast<char8_t>(s.front());
    for (const detail::Utf8Lead& row : detail::kUtf8Leads) {
        if (lead < row.first || lead > row.last)
            continue;
        constexpr ByteCount kOne{1};
        constexpr ByteOffset kSecond{1};
        const ByteOffset end = ByteOffset::of(row.length);
        for (ByteOffset at = kSecond; at < end; at += kOne) {
            if (!at.inside(s))
                return std::nullopt;
            const auto byte = static_cast<char8_t>(at.element_at(s));
            const char8_t low = at == kSecond ? row.second_first : detail::kUtf8TailFirst;
            const char8_t high = at == kSecond ? row.second_last : detail::kUtf8TailLast;
            if (byte < low || byte > high)
                return std::string_view{};
        }
        return end.head_of(s);
    }
    return std::string_view{};
}

[[nodiscard]] constexpr bool utf8_valid(std::string_view s) noexcept {
    while (!s.empty()) {
        const std::optional<std::string_view> head = utf8_head(s);
        if (!head || head->empty())
            return false;
        s.remove_prefix(head->size());
    }
    return true;
}

class Utf8Char {
    TASTY_SEAT_EXEMPT(component);

public:
    constexpr Utf8Char() noexcept = default;

    [[nodiscard]] static constexpr Utf8Char from(std::string_view sequence) noexcept {
        Utf8Char c;
        for (const char byte : sequence)
            c.bytes_.push_back(byte);
        return c;
    }

    [[nodiscard]] static constexpr Utf8Char of(char32_t scalar) noexcept {
        constexpr char32_t kOneEnd = 0x80;
        constexpr char32_t kTwoEnd = 0x800;
        constexpr char32_t kThreeEnd = 0x10000;
        constexpr char32_t kTwoMark = 0xC0;
        constexpr char32_t kThreeMark = 0xE0;
        constexpr char32_t kFourMark = 0xF0;
        constexpr char32_t kTailMark = 0x80;
        constexpr char32_t kTailMask = 0x3F;
        constexpr char32_t kOneTail = 6;
        constexpr char32_t kTwoTails = 12;
        constexpr char32_t kThreeTails = 18;
        Utf8Char c;
        const auto put = [&c](char32_t byte) {
            c.bytes_.push_back(static_cast<char>(byte));
        };
        const auto tail = [&put](char32_t bits) {
            put(kTailMark | (bits & kTailMask));
        };
        if (scalar < kOneEnd) {
            put(scalar);
        } else if (scalar < kTwoEnd) {
            put(kTwoMark | (scalar >> kOneTail));
            tail(scalar);
        } else if (scalar < kThreeEnd) {
            put(kThreeMark | (scalar >> kTwoTails));
            tail(scalar >> kOneTail);
            tail(scalar);
        } else {
            put(kFourMark | (scalar >> kThreeTails));
            tail(scalar >> kTwoTails);
            tail(scalar >> kOneTail);
            tail(scalar);
        }
        return c;
    }

    [[nodiscard]] constexpr std::string_view view() const noexcept {
        return std::string_view{bytes_.data(), bytes_.size()};
    }

    [[nodiscard]] constexpr char32_t scalar() const noexcept {
        constexpr char32_t kLeadMask = 0x7F;
        constexpr char32_t kTailMask = 0x3F;
        constexpr char32_t kOneTail = 6;
        const std::string_view all = view();
        const char32_t lead = static_cast<unsigned char>(all.front());

        char32_t value = all.size() == 1 ? lead : lead & (kLeadMask >> all.size());
        for (const char tail : all.substr(1))
            value = (value << kOneTail) | (static_cast<unsigned char>(tail) & kTailMask);
        return value;
    }

    friend constexpr bool operator==(const Utf8Char& a, const Utf8Char& b) noexcept {
        return a.view() == b.view();
    }

private:
    InplaceVector<char, 4> bytes_{};
};

}
