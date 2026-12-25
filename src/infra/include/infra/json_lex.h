// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <string_view>

#include "infra/json_integer.h"
#include "infra/parse_int.h"
#include "infra/utf8_seq.h"

namespace mister::infra {

enum class JsonRefusal : std::uint8_t {
    TooLong,
    Utf8,
    Syntax,
    ControlChar,
    Escape,
    Depth,
    DuplicateKey,
    Members,
    NotInteger,
    Range,
};

[[nodiscard]] constexpr std::string_view name(JsonRefusal refusal) noexcept {
    switch (refusal) {
        case JsonRefusal::TooLong:
            return "too_long";
        case JsonRefusal::Utf8:
            return "utf8";
        case JsonRefusal::Syntax:
            return "syntax";
        case JsonRefusal::ControlChar:
            return "control_char";
        case JsonRefusal::Escape:
            return "escape";
        case JsonRefusal::Depth:
            return "depth";
        case JsonRefusal::DuplicateKey:
            return "duplicate_key";
        case JsonRefusal::Members:
            return "members";
        case JsonRefusal::NotInteger:
            return "not_integer";
        case JsonRefusal::Range:
            return "range";
    }
    return {};
}

namespace detail {

[[nodiscard]] constexpr bool json_digit(char c) noexcept {
    return c >= '0' && c <= '9';
}

[[nodiscard]] constexpr std::string_view json_skip_space(std::string_view s) noexcept {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r'))
        s.remove_prefix(1);
    return s;
}

[[nodiscard]] inline std::optional<char16_t> json_take_unit(std::string_view& rest) noexcept {
    constexpr std::size_t kHexDigits = 4;
    if (rest.size() < kHexDigits)
        return std::nullopt;
    const std::optional<std::uint16_t> unit = parse_int<std::uint16_t>(
        rest.substr(0, kHexDigits),
        Radix::Hex
    );
    if (!unit)
        return std::nullopt;
    rest.remove_prefix(kHexDigits);
    return static_cast<char16_t>(*unit);
}

[[nodiscard]] inline std::expected<Utf8Char, JsonRefusal> json_take_scalar(
    std::string_view& rest
) noexcept {
    constexpr char16_t kHighFirst = 0xD800;
    constexpr char16_t kLowFirst = 0xDC00;
    constexpr char16_t kLowLast = 0xDFFF;
    constexpr char32_t kPlaneFirst = 0x10000;
    constexpr char32_t kHalfBits = 10;
    const std::optional<char16_t> first = json_take_unit(rest);
    if (!first || *first == u'\0')
        return std::unexpected(JsonRefusal::Escape);
    if (*first < kHighFirst || *first > kLowLast)
        return Utf8Char::of(*first);
    if (*first >= kLowFirst || !rest.starts_with("\\u")) {
        return std::unexpected(JsonRefusal::Escape);
    }
    rest.remove_prefix(std::string_view{"\\u"}.size());
    const std::optional<char16_t> second = json_take_unit(rest);
    if (!second || *second < kLowFirst || *second > kLowLast) {
        return std::unexpected(JsonRefusal::Escape);
    }
    const char32_t high = static_cast<char32_t>(*first - kHighFirst);
    const char32_t low = static_cast<char32_t>(*second - kLowFirst);
    return Utf8Char::of(static_cast<char32_t>(kPlaneFirst + (high << kHalfBits) + low));
}

[[nodiscard]] inline std::expected<Utf8Char, JsonRefusal> json_take_char(
    std::string_view& rest
) noexcept {
    constexpr unsigned char kFirstPrintable = ' ';
    const char c = rest.front();
    if (static_cast<unsigned char>(c) < kFirstPrintable) {
        return std::unexpected(JsonRefusal::ControlChar);
    }
    if (c != '\\') {
        const std::optional<std::string_view> head = utf8_head(rest);
        if (!head || head->empty())
            return std::unexpected(JsonRefusal::Utf8);
        rest.remove_prefix(head->size());
        return Utf8Char::from(*head);
    }
    rest.remove_prefix(1);
    if (rest.empty())
        return std::unexpected(JsonRefusal::Syntax);
    const char mark = rest.front();
    rest.remove_prefix(1);
    switch (mark) {
        case '"':
        case '\\':
        case '/':
            return Utf8Char::of(static_cast<char32_t>(mark));
        case 'b':
            return Utf8Char::of(U'\b');
        case 'f':
            return Utf8Char::of(U'\f');
        case 'n':
            return Utf8Char::of(U'\n');
        case 'r':
            return Utf8Char::of(U'\r');
        case 't':
            return Utf8Char::of(U'\t');
        case 'u':
            return json_take_scalar(rest);
        default:
            return std::unexpected(JsonRefusal::Escape);
    }
}

[[nodiscard]] inline std::expected<std::string_view, JsonRefusal> json_take_string(
    std::string_view& rest
) noexcept {
    const std::string_view body = rest;
    while (!rest.empty()) {
        if (rest.front() == '"') {
            const std::string_view taken = body.substr(0, body.size() - rest.size());
            rest.remove_prefix(1);
            return taken;
        }
        const std::expected<Utf8Char, JsonRefusal> c = json_take_char(rest);
        if (!c)
            return std::unexpected(c.error());
    }
    return std::unexpected(JsonRefusal::Syntax);
}

[[nodiscard]] inline std::expected<std::string_view, JsonRefusal> json_take_integer(
    std::string_view& rest
) noexcept {
    std::string_view s = rest;
    if (s.starts_with('-'))
        s.remove_prefix(1);
    if (s.empty() || !json_digit(s.front()))
        return std::unexpected(JsonRefusal::Syntax);
    const bool leading_zero = s.front() == '0';
    s.remove_prefix(1);
    if (leading_zero && !s.empty() && json_digit(s.front())) {
        return std::unexpected(JsonRefusal::Syntax);
    }
    while (!s.empty() && json_digit(s.front()))
        s.remove_prefix(1);
    if (s.starts_with('.') || s.starts_with('e') || s.starts_with('E')) {
        return std::unexpected(JsonRefusal::NotInteger);
    }
    const std::string_view text = rest.substr(0, rest.size() - s.size());
    const std::optional<std::int64_t> value = parse_int<std::int64_t>(text);
    if (!value || JsonInteger{*value} > kJsonMaxInteger || JsonInteger{*value} < kJsonMinInteger) {
        return std::unexpected(JsonRefusal::Range);
    }
    rest = s;
    return text;
}

[[nodiscard]] constexpr bool json_ends_scalar(char c) noexcept {
    return c == ' ' || c == '\t' || c == '\r' || c == ',' || c == '}' || c == ']';
}

[[nodiscard]] inline std::string_view json_value_at(std::string_view rest) noexcept {
    std::string_view s = rest;
    int open = 0;
    do {
        if (s.empty())
            break;
        const char c = s.front();
        if (c == '"') {
            s.remove_prefix(1);
            (void)json_take_string(s);
        } else if (c == '{' || c == '[') {
            ++open;
            s.remove_prefix(1);
        } else if (c == '}' || c == ']') {
            --open;
            s.remove_prefix(1);
        } else if (open > 0) {
            s.remove_prefix(1);
        } else {
            while (!s.empty() && !json_ends_scalar(s.front()))
                s.remove_prefix(1);
        }
    } while (open > 0);
    return rest.substr(0, rest.size() - s.size());
}

}

}
