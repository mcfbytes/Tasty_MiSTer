// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>

#include "infra/utf8_seq.h"

namespace mister::infra {

namespace detail {

inline constexpr char32_t kPairFirst = 0x10000;
inline constexpr char32_t kHalfBits = 10;
inline constexpr char32_t kHalfMask = 0x3FF;
inline constexpr char16_t kHighFirst = 0xD800;
inline constexpr char16_t kLowFirst = 0xDC00;
inline constexpr char16_t kLowLast = 0xDFFF;

}

inline constexpr char16_t kNoCharacter = 0xFFFD;

[[nodiscard]] constexpr std::u16string utf16_of(std::string_view text) {
    std::u16string out;
    while (!text.empty()) {
        const std::optional<std::string_view> head = utf8_head(text);
        if (!head || head->empty()) {
            out.push_back(kNoCharacter);
            text.remove_prefix(1);
            continue;
        }
        text.remove_prefix(head->size());
        const char32_t scalar = Utf8Char::from(*head).scalar();
        if (scalar < detail::kPairFirst) {
            out.push_back(static_cast<char16_t>(scalar));
            continue;
        }
        const char32_t rest = scalar - detail::kPairFirst;
        out.push_back(static_cast<char16_t>(detail::kHighFirst + (rest >> detail::kHalfBits)));
        out.push_back(static_cast<char16_t>(detail::kLowFirst + (rest & detail::kHalfMask)));
    }
    return out;
}

[[nodiscard]] constexpr std::string utf8_of(std::u16string_view units) {
    std::string out;
    while (!units.empty()) {
        const char16_t unit = units.front();
        units.remove_prefix(1);
        char32_t scalar = unit;
        if (unit >= detail::kHighFirst && unit <= detail::kLowLast) {
            const bool is_pair = unit < detail::kLowFirst
                && !units.empty()
                && units.front() >= detail::kLowFirst
                && units.front() <= detail::kLowLast;
            scalar = kNoCharacter;
            if (is_pair) {
                const char32_t high = char32_t{unit} - detail::kHighFirst;
                const char32_t low = char32_t{units.front()} - detail::kLowFirst;
                scalar = detail::kPairFirst + (high << detail::kHalfBits) + low;
                units.remove_prefix(1);
            }
        }
        out.append(Utf8Char::of(scalar).view());
    }
    return out;
}

[[nodiscard]] constexpr char16_t utf16_upper(char16_t c) noexcept {
    const auto in = [c](char16_t first, char16_t last) {
        return c >= first && c <= last;
    };
    const auto back = [c](char16_t distance) {
        return static_cast<char16_t>(c - distance);
    };
    constexpr char16_t kDivision = 0x00F7;
    constexpr char16_t kFinalSigma = 0x03C2;
    const bool is_odd = (c & 1) != 0;
    if (in(u'a', u'z')
        || (in(0x00E0, 0x00FE) && c != kDivision)
        || (in(0x03B1, 0x03C9) && c != kFinalSigma)
        || in(0x0430, 0x044F)) {
        return back(0x20);
    }
    if (c == 0x00FF)
        return 0x0178;

    if (in(0x0100, 0x012F) || in(0x0132, 0x0137) || in(0x014A, 0x0177))
        return is_odd ? back(1) : c;
    if (in(0x0139, 0x0148) || in(0x0179, 0x017E))
        return is_odd ? c : back(1);
    if (in(0x0450, 0x045F))
        return back(0x50);
    return c;
}

[[nodiscard]] constexpr bool utf16_ieq(std::u16string_view a, std::u16string_view b) noexcept {
    return std::ranges::equal(a, b, {}, utf16_upper, utf16_upper);
}

static_assert(utf16_upper(u'z') == u'Z' && utf16_upper(u'Z') == u'Z' && utf16_upper(u'0') == u'0');
static_assert(utf16_upper(0x00E4) == 0x00C4 && utf16_upper(0x00F7) == 0x00F7);
static_assert(utf16_upper(0x0101) == 0x0100 && utf16_upper(0x013A) == 0x0139);
static_assert(utf16_upper(0x044F) == 0x042F && utf16_upper(0x0451) == 0x0401);

}
