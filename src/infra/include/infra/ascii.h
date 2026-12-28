// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <compare>
#include <concepts>
#include <cstddef>
#include <optional>
#include <string_view>

#include "infra/byte_count.h"
#include "infra/byte_offset.h"
#include "infra/index_range.h"

namespace mister::infra {

[[nodiscard]] constexpr char ascii_lower(char c) noexcept {
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

[[nodiscard]] constexpr char ascii_upper(char c) noexcept {
    return (c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : c;
}

[[nodiscard]] constexpr bool ascii_alnum(char c) noexcept {
    const auto u = static_cast<unsigned char>(c);
    return (u >= '0' && u <= '9') || (u >= 'A' && u <= 'Z') || (u >= 'a' && u <= 'z');
}

[[nodiscard]] constexpr bool ascii_space(char c) noexcept {
    const auto u = static_cast<unsigned char>(c);
    return u == ' ' || (u >= 0x09 && u <= 0x0d);
}

[[nodiscard]] constexpr bool ascii_blank(char c) noexcept {
    return c == ' ' || c == '\t';
}

[[nodiscard]] constexpr bool ascii_control(char c) noexcept {
    constexpr unsigned char kFirstPrintable = 0x20;
    constexpr unsigned char kDel = 0x7F;
    const auto u = static_cast<unsigned char>(c);
    return u < kFirstPrintable || u == kDel;
}

[[nodiscard]] constexpr bool ieq(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size())
        return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (ascii_lower(a[i]) != ascii_lower(b[i]))
            return false;
    }
    return true;
}

[[nodiscard]] constexpr bool istarts_with(std::string_view s, std::string_view p) noexcept {
    return s.size() >= p.size() && ieq(s.substr(0, p.size()), p);
}

[[nodiscard]] constexpr bool iends_with(std::string_view s, std::string_view p) noexcept {
    return s.size() >= p.size() && ieq(s.substr(s.size() - p.size()), p);
}

[[nodiscard]] constexpr std::optional<ByteOffset> ifind(
    std::string_view hay,
    std::string_view needle
) noexcept {
    if (needle.empty())
        return ByteOffset{0};
    if (hay.size() < needle.size())
        return std::nullopt;
    for (std::size_t i = 0; i + needle.size() <= hay.size(); ++i) {
        if (ieq(hay.substr(i, needle.size()), needle))
            return ByteOffset{i};
    }
    return std::nullopt;
}

[[nodiscard]] constexpr bool icontains(std::string_view hay, std::string_view needle) noexcept {
    return ifind(hay, needle).has_value();
}

[[nodiscard]] constexpr std::strong_ordering icompare_n(
    std::string_view a,
    std::string_view b,
    ByteCount count
) noexcept {
    for (const ByteOffset i : affine::indices<ByteOffset>(count)) {
        const int ca = i.inside(a) ? static_cast<unsigned char>(ascii_lower(i.element_at(a))) : 0;
        const int cb = i.inside(b) ? static_cast<unsigned char>(ascii_lower(i.element_at(b))) : 0;
        if (ca != cb)
            return ca < cb ? std::strong_ordering::less : std::strong_ordering::greater;
        if (ca == 0)
            return std::strong_ordering::equal;
    }
    return std::strong_ordering::equal;
}

[[nodiscard]] constexpr std::weak_ordering icompare(
    std::string_view a,
    std::string_view b
) noexcept {
    const std::size_t n = a.size() < b.size() ? a.size() : b.size();
    for (std::size_t i = 0; i < n; ++i) {
        const int d = static_cast<unsigned char>(ascii_lower(a[i]))
            - static_cast<unsigned char>(ascii_lower(b[i]));
        if (d != 0)
            return d < 0 ? std::weak_ordering::less : std::weak_ordering::greater;
    }
    if (a.size() == b.size())
        return std::weak_ordering::equivalent;
    return a.size() < b.size() ? std::weak_ordering::less : std::weak_ordering::greater;
}

[[nodiscard]] constexpr std::string_view next_line(std::string_view& rest) noexcept {
    const std::size_t nl = rest.find('\n');
    const std::string_view line = rest.substr(0, nl);
    rest.remove_prefix(nl == std::string_view::npos ? rest.size() : nl + 1);
    return line;
}

struct Prefix {
    std::string_view text{};
};

[[nodiscard]] constexpr std::optional<std::string_view> strip_prefix(
    std::string_view s,
    Prefix prefix
) noexcept {
    if (!s.starts_with(prefix.text))
        return std::nullopt;
    return s.substr(prefix.text.size());
}

template <class P>
    requires std::predicate<const P&, char>
[[nodiscard]] constexpr std::string_view trim_start_matches(
    std::string_view s,
    P matches
) noexcept {
    while (!s.empty() && matches(s.front()))
        s.remove_prefix(1);
    return s;
}

template <class P>
    requires std::predicate<const P&, char>
[[nodiscard]] constexpr std::string_view trim_end_matches(std::string_view s, P matches) noexcept {
    while (!s.empty() && matches(s.back()))
        s.remove_suffix(1);
    return s;
}

template <class P>
    requires std::predicate<const P&, char>
[[nodiscard]] constexpr std::string_view trim_matches(std::string_view s, P matches) noexcept {
    return trim_start_matches(trim_end_matches(s, matches), matches);
}

[[nodiscard]] constexpr std::string_view trim_start_matches(
    std::string_view s,
    std::string_view set
) noexcept {
    return trim_start_matches(s, [set](char c) { return set.find(c) != std::string_view::npos; });
}

[[nodiscard]] constexpr std::string_view trim_end_matches(
    std::string_view s,
    std::string_view set
) noexcept {
    return trim_end_matches(s, [set](char c) { return set.find(c) != std::string_view::npos; });
}

[[nodiscard]] constexpr std::string_view trim_matches(
    std::string_view s,
    std::string_view set
) noexcept {
    return trim_start_matches(trim_end_matches(s, set), set);
}

static_assert(ascii_upper('q') == 'Q' && ascii_upper('Q') == 'Q' && ascii_upper('@') == '@');
static_assert(ascii_blank('\t') && ascii_blank(' ') && !ascii_blank('\r') && !ascii_blank('\n'));
static_assert(
    ascii_control('\0')
    && ascii_control('\x1F')
    && ascii_control('\x7F')
    && !ascii_control(' ')
    && !ascii_control('\x80')
);
static_assert([] {
    std::string_view rest = "ab\n\ncd";
    const std::string_view a = next_line(rest);
    const std::string_view empty = next_line(rest);
    const std::string_view c = next_line(rest);
    return a == "ab" && empty.empty() && c == "cd" && rest.empty() && next_line(rest).empty();
}());
static_assert(
    trim_start_matches(" \t a \t", " \t") == "a \t"
    && trim_end_matches(" \t a \t", " \t") == " \t a"
    && trim_matches(" \t a \t", " \t") == "a"
    && trim_matches("  ", " ").empty()
);
static_assert(
    trim_matches("\ta b\t", ascii_blank) == "a b"
    && trim_end_matches("ab\r\n", [](char c) { return c == '\n' || c == '\r'; }) == "ab"
);

}
