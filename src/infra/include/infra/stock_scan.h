// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <string_view>
#include <system_error>

#include "infra/ascii.h"

namespace mister::infra::stock_scan {

enum class Radix : std::uint8_t { Auto = 0, Oct = 8, Dec = 10, Hex = 16 };

[[nodiscard]] constexpr int base_of(Radix r) noexcept {
    return static_cast<int>(r);
}

inline constexpr std::uint64_t kUnsignedLongMax = std::numeric_limits<std::uint32_t>::max();
inline constexpr std::uint32_t kLongMax = static_cast<std::uint32_t>(
    std::numeric_limits<std::int32_t>::max()
);
inline constexpr std::uint32_t kLongMinMagnitude = kLongMax + 1u;

inline constexpr std::uint64_t kLongMagnitudeBound = kLongMinMagnitude;

inline constexpr long long kAtoiAccumulatorCap = 100'000'000'000ll;

[[nodiscard]] constexpr bool is_c_space(char c) noexcept {
    return infra::ascii_space(c);
}

[[nodiscard]] constexpr int digit_val(char c) noexcept {
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'z')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'Z')
        return c - 'A' + 10;
    return -1;
}

struct Scan {
    std::uint32_t value = 0;
    std::size_t used = 0;
};

namespace detail {

struct Parse {
    bool neg = false;
    std::uint64_t mag = 0;
    bool over = false;
    std::size_t used = 0;
    bool any = false;
};

[[nodiscard]] constexpr Parse parse(std::string_view s, Radix radix, std::uint64_t cap) noexcept {
    Parse p;
    int base = base_of(radix);
    std::size_t i = 0;
    while (i < s.size() && is_c_space(s[i]))
        ++i;
    if (i < s.size() && (s[i] == '+' || s[i] == '-')) {
        p.neg = (s[i] == '-');
        ++i;
    }
    if (radix == Radix::Hex || radix == Radix::Auto) {
        if (i + 1 < s.size() && s[i] == '0' && (s[i + 1] == 'x' || s[i + 1] == 'X')) {
            if (i + 2 < s.size() && digit_val(s[i + 2]) >= 0 && digit_val(s[i + 2]) < 16) {
                i += 2;
                base = 16;
            } else {
                p.used = i + 1;
                p.any = true;
                return p;
            }
        } else if (radix == Radix::Auto) {
            base = (i < s.size() && s[i] == '0') ? 8 : 10;
        }
    }
    while (i < s.size()) {
        const int d = digit_val(s[i]);
        if (d < 0 || d >= base)
            break;
        p.any = true;
        if (!p.over) {
            p.mag = p.mag * static_cast<unsigned>(base) + static_cast<unsigned>(d);
            if (p.mag > cap)
                p.over = true;
        }
        ++i;
    }
    if (p.any)
        p.used = i;
    return p;
}

}

[[nodiscard]] constexpr Scan scan_ul(std::string_view s, Radix radix) noexcept {
    const detail::Parse p = detail::parse(s, radix, kUnsignedLongMax);
    if (!p.any)
        return Scan{};
    std::uint32_t v = p.over ? static_cast<std::uint32_t>(kUnsignedLongMax)
                             : static_cast<std::uint32_t>(p.mag);
    if (p.neg && !p.over)
        v = 0u - v;
    return Scan{v, p.used};
}

[[nodiscard]] constexpr Scan scan_l(std::string_view s, Radix radix) noexcept {
    const detail::Parse p = detail::parse(s, radix, kLongMagnitudeBound);
    if (!p.any)
        return Scan{};
    std::uint32_t v = 0;
    if (p.neg) {
        v = (p.over || p.mag >= kLongMinMagnitude) ? kLongMinMagnitude
                                                   : 0u - static_cast<std::uint32_t>(p.mag);
    } else {
        v = (p.over || p.mag > kLongMax) ? kLongMax : static_cast<std::uint32_t>(p.mag);
    }
    return Scan{v, p.used};
}

[[nodiscard]] constexpr int scan_atoi(std::string_view s) noexcept {
    std::size_t i = 0;
    while (i < s.size() && is_c_space(s[i]))
        ++i;
    bool neg = false;
    if (i < s.size() && (s[i] == '+' || s[i] == '-')) {
        neg = (s[i] == '-');
        ++i;
    }
    long long acc = 0;
    while (i < s.size() && s[i] >= '0' && s[i] <= '9') {
        if (acc < kAtoiAccumulatorCap)
            acc = acc * 10 + (s[i] - '0');
        ++i;
    }
    return static_cast<int>(neg ? -acc : acc);
}

struct WideScan {
    std::uint64_t bits = 0;
    std::size_t used = 0;
};

namespace detail {

inline constexpr std::uint64_t kLongLongMinMagnitude = std::uint64_t{1} << 63U;

struct WideParse {
    bool neg = false;
    std::uint64_t mag = 0;
    bool over = false;
    std::size_t used = 0;
};

[[nodiscard]] constexpr WideParse parse_wide(std::string_view s) noexcept {
    WideParse p;
    std::size_t i = 0;
    while (i < s.size() && is_c_space(s[i]))
        ++i;
    if (i < s.size() && (s[i] == '+' || s[i] == '-')) {
        p.neg = (s[i] == '-');
        ++i;
    }
    unsigned base = 10;
    if (i < s.size() && s[i] == '0') {
        base = 8;
        if (i + 2 < s.size()) {
            const char mark = infra::ascii_lower(s[i + 1]);
            const int next = digit_val(s[i + 2]);
            if (mark == 'x' && next >= 0 && next < 16) {
                base = 16;
                i += 2;
            } else if (mark == 'b' && (next == 0 || next == 1)) {
                base = 2;
                i += 2;
            }
        }
    }
    const std::size_t first = i;
    for (; i < s.size(); ++i) {
        const int d = digit_val(s[i]);
        if (d < 0 || static_cast<unsigned>(d) >= base)
            break;
        const auto digit = static_cast<std::uint64_t>(d);
        if (p.mag > (std::numeric_limits<std::uint64_t>::max() - digit) / base)
            p.over = true;
        if (!p.over)
            p.mag = p.mag * base + digit;
    }
    if (i != first)
        p.used = i;
    return p;
}

}

[[nodiscard]] constexpr WideScan scan_ull_auto(std::string_view s) noexcept {
    const detail::WideParse p = detail::parse_wide(s);
    if (p.used == 0)
        return WideScan{};
    if (p.over)
        return WideScan{std::numeric_limits<std::uint64_t>::max(), p.used};
    return WideScan{p.neg ? 0U - p.mag : p.mag, p.used};
}

[[nodiscard]] constexpr WideScan scan_ll_auto(std::string_view s) noexcept {
    const detail::WideParse p = detail::parse_wide(s);
    if (p.used == 0)
        return WideScan{};
    const bool past = p.over || p.mag >= detail::kLongLongMinMagnitude;
    if (p.neg) {
        return WideScan{past ? detail::kLongLongMinMagnitude : 0U - p.mag, p.used};
    }
    return WideScan{past ? detail::kLongLongMinMagnitude - 1U : p.mag, p.used};
}

namespace detail {

enum class Conversion : std::uint8_t {
    Signed,
    Unsigned,
    Hex,
};

[[nodiscard]] constexpr bool bare_hex_prefix(std::string_view s) noexcept {
    std::size_t i = 0;
    while (i < s.size() && is_c_space(s[i]))
        ++i;
    if (i < s.size() && (s[i] == '+' || s[i] == '-'))
        ++i;
    if (i + 1 >= s.size() || s[i] != '0' || infra::ascii_lower(s[i + 1]) != 'x')
        return false;
    return i + 2 >= s.size() || digit_val(s[i + 2]) < 0 || digit_val(s[i + 2]) >= 16;
}

[[nodiscard]] constexpr Scan convert(std::string_view s, Conversion c) noexcept {
    switch (c) {
        case Conversion::Signed:
            return scan_l(s, Radix::Dec);
        case Conversion::Unsigned:
            return scan_ul(s, Radix::Dec);
        case Conversion::Hex:
            return bare_hex_prefix(s) ? Scan{} : scan_ul(s, Radix::Hex);
    }
    return Scan{};
}

template <class T>
[[nodiscard]] constexpr std::size_t scan_list(
    std::string_view s,
    char sep,
    std::span<T> out,
    Conversion c
) noexcept {
    std::size_t n = 0;
    for (T& slot : out) {
        if (n != 0 && sep != ' ') {
            if (s.empty() || s.front() != sep)
                break;
            s.remove_prefix(1);
        }
        const Scan got = convert(s, c);
        if (got.used == 0)
            break;
        slot = static_cast<T>(got.value);
        s.remove_prefix(got.used);
        ++n;
    }
    return n;
}

}

[[nodiscard]] constexpr std::size_t scan_i32s(
    std::string_view s,
    char sep,
    std::span<std::int32_t> out
) noexcept {
    return detail::scan_list(s, sep, out, detail::Conversion::Signed);
}

[[nodiscard]] constexpr std::size_t scan_u32s(
    std::string_view s,
    char sep,
    std::span<std::uint32_t> out
) noexcept {
    return detail::scan_list(s, sep, out, detail::Conversion::Unsigned);
}

[[nodiscard]] constexpr std::size_t scan_hex32s(
    std::string_view s,
    char sep,
    std::span<std::uint32_t> out
) noexcept {
    return detail::scan_list(s, sep, out, detail::Conversion::Hex);
}

struct FloatScan {
    float value = 0.0F;
    std::size_t used = 0;
};

namespace detail {

[[nodiscard]] constexpr bool hex_float_head(std::string_view s) noexcept {
    if (s.size() < 3 || s[0] != '0' || infra::ascii_lower(s[1]) != 'x')
        return false;
    const std::size_t at = (s[2] == '.') ? 3 : 2;
    return at < s.size() && digit_val(s[at]) >= 0 && digit_val(s[at]) < 16;
}

[[nodiscard]] constexpr bool overflows(std::string_view match, bool hex) noexcept {
    const std::size_t mark = match.find_first_of(hex ? "pP" : "eE");
    const std::string_view mantissa = match.substr(0, mark);
    const std::size_t point = std::min(mantissa.find('.'), mantissa.size());
    const std::size_t lead = mantissa.find_first_not_of("0.");
    if (lead == std::string_view::npos)
        return false;
    std::int64_t order = lead < point ? static_cast<std::int64_t>(point - lead) - 1
                                      : -static_cast<std::int64_t>(lead - point);
    if (hex)
        order *= 4;
    if (mark == std::string_view::npos)
        return order >= 0;
    std::string_view digits = match.substr(mark + 1);
    const bool neg = !digits.empty() && digits.front() == '-';
    if (!digits.empty() && (digits.front() == '-' || digits.front() == '+'))
        digits.remove_prefix(1);
    constexpr std::int64_t kExponentCap = 100'000;
    std::int64_t exponent = 0;
    for (const char c : digits)
        exponent = std::min<std::int64_t>(exponent * 10 + (c - '0'), kExponentCap);
    return order + (neg ? -exponent : exponent) >= 0;
}

}

[[nodiscard]] inline FloatScan scan_f32(std::string_view s) noexcept {
    std::size_t i = 0;
    while (i < s.size() && is_c_space(s[i]))
        ++i;
    const bool neg = i < s.size() && s[i] == '-';
    if (i < s.size() && (s[i] == '+' || s[i] == '-'))
        ++i;

    if (i < s.size() && (s[i] == '+' || s[i] == '-'))
        return FloatScan{};
    const bool hex = detail::hex_float_head(s.substr(i));
    if (hex)
        i += 2;
    const std::string_view body = s.substr(i);
    float value = 0.0F;
    const auto got = std::from_chars(
        body.data(),
        body.data() + body.size(),
        value,
        hex ? std::chars_format::hex : std::chars_format::general
    );
    if (got.ec == std::errc::invalid_argument)
        return FloatScan{};
    const auto length = static_cast<std::size_t>(got.ptr - body.data());
    if (got.ec == std::errc::result_out_of_range) {
        value = detail::overflows(body.substr(0, length), hex)
            ? std::numeric_limits<float>::infinity()
            : 0.0F;
    }
    return FloatScan{neg ? -value : value, i + length};
}

}
