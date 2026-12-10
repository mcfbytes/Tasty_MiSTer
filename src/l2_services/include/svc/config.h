// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <span>
#include <string_view>
#include <variant>

#include "infra/fixed_str.h"
#include "infra/error.h"
#include "svc/parse_error.h"

namespace mister::svc {

inline constexpr std::size_t kNumIniOptions = 111;

inline constexpr std::size_t kNumExtOptions = 15;

inline constexpr std::size_t kMaxParseErrors = 4;

enum class OptionType : std::uint8_t {
    U8,
    U16,
    U32,
    I32,
    Str,
    Array,
    I8,
    I16,
    Hex8,
    Hex16,
    Hex32,
    F32,
    Hex32Arr,
    StrArr,
};

struct OptionShape {

    struct Int {
        std::int64_t min;
        std::int64_t max;
        std::int64_t def;
    };

    struct Str {
        std::int64_t max;
    };

    struct StrArr {
        std::int64_t slots;
        std::int64_t max;
    };

    using Shape = std::variant<Int, Str, StrArr>;
    static_assert(std::variant_size_v<Shape> == 3, "OptionShape: one name per arm");
    Shape value;

    constexpr OptionShape(Int shape) noexcept : value(shape) {}

    constexpr OptionShape(Str shape) noexcept : value(shape) {}

    constexpr OptionShape(StrArr shape) noexcept : value(shape) {}

    [[nodiscard]] constexpr const Int& as_int() const noexcept { return std::get<Int>(value); }

    [[nodiscard]] constexpr const Str& as_str() const noexcept { return std::get<Str>(value); }

    [[nodiscard]] constexpr const StrArr& as_strarr() const noexcept {
        return std::get<StrArr>(value);
    }
};

struct Option {
    std::string_view name;
    OptionType type;
    OptionShape shape;
    std::uint16_t offset;
    std::uint16_t length;

    bool sentinel_default;
};

std::span<const Option> option_schema();

std::span<const Option> option_schema_ext();

enum class SectionMatch : std::uint8_t {
    Global,
    ExactCoreName,
    VideoQualified,
    VideoUnqualified,
    PrefixWildcard,
    NoMatch,
};

}
