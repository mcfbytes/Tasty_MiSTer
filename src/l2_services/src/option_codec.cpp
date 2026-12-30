// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/option_codec.h"

#include <bit>
#include <optional>

#include "infra/stock_scan.h"

namespace mister::svc {

namespace {

bool has_hex_prefix(std::string_view text) {
    return text.size() >= 2 && text[0] == '0' && (text[1] == 'x' || text[1] == 'X');
}

struct ParseFindings {
    bool trailing = false;
    bool out_of_range = false;
    bool invalid_format = false;

    [[nodiscard]] constexpr std::optional<ParseError::Kind> diagnostic() const noexcept {
        if (trailing)
            return ParseError::Kind::NotANumber;
        if (out_of_range)
            return ParseError::Kind::OutOfRange;
        if (invalid_format)
            return ParseError::Kind::InvalidFormat;
        return std::nullopt;
    }
};

ParsedValue parse_unsigned_row(const Option& o, std::string_view text, bool invalid_format) {

    const infra::stock_scan::Scan raw = infra::stock_scan::scan_ul(
        text,
        infra::stock_scan::Radix::Auto
    );
    const std::int64_t before{raw.value};
    const std::int64_t after = clamp_to_row(o, before);
    return {
        static_cast<std::uint32_t>(after),
        ParseFindings{
            .trailing = raw.used != text.size(),
            .out_of_range = after != before,
            .invalid_format = invalid_format
        }
            .diagnostic()
    };
}

}

std::int64_t clamp_to_row(const Option& o, std::int64_t v) noexcept {
    const OptionShape::Int& range = o.shape.as_int();
    if (v < range.min)
        return range.min;
    if (v > range.max)
        return range.max;
    return v;
}

ParsedValue parse_unsigned(const Option& o, std::string_view text) {
    return parse_unsigned_row(o, text, false);
}

ParsedValue parse_hex(const Option& o, std::string_view text) {
    return parse_unsigned_row(o, text, !has_hex_prefix(text));
}

ParsedValue parse_signed(const Option& o, std::string_view text) {
    const infra::stock_scan::Scan raw = infra::stock_scan::scan_l(
        text,
        infra::stock_scan::Radix::Auto
    );
    const std::int32_t i32 = static_cast<std::int32_t>(raw.value);
    const std::int64_t before = i32;
    const std::int64_t after = clamp_to_row(o, before);
    return {
        static_cast<std::uint32_t>(static_cast<std::int32_t>(after)),
        ParseFindings{.trailing = raw.used != text.size(), .out_of_range = after != before}
            .diagnostic()
    };
}

ParsedValue parse_float(const Option& o, std::string_view text) {
    const infra::stock_scan::FloatScan raw = infra::stock_scan::scan_f32(text);
    float f32 = raw.value;
    const OptionShape::Int& range = o.shape.as_int();
    const float lo = static_cast<float>(range.min);
    const float hi = static_cast<float>(range.max);
    bool out_of_range = true;
    if (f32 < lo)
        f32 = lo;
    else if (f32 > hi)
        f32 = hi;
    else
        out_of_range = false;
    return {
        std::bit_cast<std::uint32_t>(f32),
        ParseFindings{.trailing = raw.used != text.size(), .out_of_range = out_of_range}
            .diagnostic()
    };
}

}
