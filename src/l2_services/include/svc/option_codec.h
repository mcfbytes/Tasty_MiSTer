// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <string_view>

#include "infra/message_sum.h"
#include "svc/config.h"
#include "svc/parse_error.h"

namespace mister::svc {

struct ParsedValue {
    std::uint32_t bits = 0;
    std::optional<ParseError::Kind> error{};
};

enum class FieldShape : std::uint8_t {
    Inert,
    Scalar,
    String,
    StringSlots,
    CountedU32,
};

ParsedValue parse_unsigned(const Option& o, std::string_view text);
ParsedValue parse_hex(const Option& o, std::string_view text);
ParsedValue parse_signed(const Option& o, std::string_view text);
ParsedValue parse_float(const Option& o, std::string_view text);

struct OptionCodec {
    OptionType type;
    std::size_t width;
    FieldShape shape;
    ParsedValue (*parse)(const Option&, std::string_view);
};

inline constexpr OptionCodec kOptionCodecs[] = {
    {OptionType::U8, 1, FieldShape::Scalar, parse_unsigned},
    {OptionType::U16, 2, FieldShape::Scalar, parse_unsigned},
    {OptionType::U32, 4, FieldShape::Scalar, parse_unsigned},
    {OptionType::I32, 4, FieldShape::Scalar, parse_signed},
    {OptionType::Str, 0, FieldShape::String, nullptr},
    {OptionType::Array, 0, FieldShape::CountedU32, parse_unsigned},
    {OptionType::I8, 1, FieldShape::Scalar, parse_signed},
    {OptionType::I16, 2, FieldShape::Scalar, parse_signed},
    {OptionType::Hex8, 1, FieldShape::Scalar, parse_hex},
    {OptionType::Hex16, 2, FieldShape::Scalar, parse_hex},
    {OptionType::Hex32, 4, FieldShape::Scalar, parse_hex},
    {OptionType::F32, 4, FieldShape::Scalar, parse_float},
    {OptionType::Hex32Arr, 0, FieldShape::CountedU32, parse_hex},
    {OptionType::StrArr, 0, FieldShape::StringSlots, nullptr},
};

consteval bool codecs_in_enum_order() {
    for (std::size_t i = 0; i < std::size(kOptionCodecs); ++i) {
        if (static_cast<std::size_t>(kOptionCodecs[i].type) != i)
            return false;
    }
    return true;
}

static_assert(codecs_in_enum_order(), "kOptionCodecs must list OptionType in enumerator order");
static_assert(
    std::size(kOptionCodecs) == static_cast<std::size_t>(OptionType::StrArr) + 1,
    "every OptionType needs a codec row"
);

inline constexpr OptionCodec kInertCodec{OptionType::U8, 0, FieldShape::Inert, nullptr};

[[nodiscard]] constexpr const OptionCodec& codec_for(OptionType t) noexcept {
    const std::size_t i = infra::ordinal(t);
    return i < std::size(kOptionCodecs) ? kOptionCodecs[i] : kInertCodec;
}

[[nodiscard]] std::int64_t clamp_to_row(const Option& o, std::int64_t v) noexcept;

}
