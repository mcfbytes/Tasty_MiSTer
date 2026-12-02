// SPDX-License-Identifier: GPL-3.0-or-later
#include "config_detail.h"
#include "infra/ascii.h"
#include "svc/config.h"
#include "svc/config_snapshot.h"
#include "svc/option_codec.h"

#include <cstddef>
#include <iterator>
#include <span>

namespace mister::svc {
namespace {

using infra::ieq;
using detail::kExtSchema;
using detail::kSchema;

static_assert(std::size(kSchema) == kNumIniOptions, "req: ini_vars[] has exactly 111 entries");
static_assert(
    std::size(kExtSchema) == kNumExtOptions,
    "kNumExtOptions must count the tasty-only rows exactly"
);

consteval std::size_t count_sentinels() {
    std::size_t n = 0;
    for (const Option& o : kSchema) {
        if (o.sentinel_default)
            ++n;
    }
    return n;
}

static_assert(
    count_sentinels() == 3,
    "req: exactly three options have "
    "a compiled-in default outside [Int::min, Int::max]"
);

static_assert(
    sizeof(ConfigValues) <= 0xFFFF,
    "Option::offset is uint16_t; ConfigValues must stay addressable"
);

constexpr std::size_t type_width(OptionType t) {
    return codec_for(t).width;
}

consteval bool rows_fit(std::span<const Option> rows) {
    for (const Option& o : rows) {
        const std::size_t span = (o.length != 0) ? o.length : type_width(o.type);
        if (span == 0)
            return false;
        if (std::size_t{o.offset} + span > sizeof(ConfigValues))
            return false;
        if (o.type == OptionType::Str && static_cast<std::size_t>(o.shape.as_str().max) > o.length)
            return false;
        if (o.type == OptionType::StrArr) {
            const OptionShape::StrArr& arr = o.shape.as_strarr();
            if (static_cast<std::size_t>(arr.slots) * static_cast<std::size_t>(arr.max) != o.length)
                return false;
        }
    }
    return true;
}

static_assert(rows_fit(kSchema), "a schema row addresses memory outside ConfigValues");
static_assert(rows_fit(kExtSchema), "an ext row addresses memory outside ConfigValues");

consteval bool shape_agrees_with_type(const Option& o) {
    switch (codec_for(o.type).shape) {
        case FieldShape::Scalar:
        case FieldShape::CountedU32:
            return std::holds_alternative<OptionShape::Int>(o.shape.value);
        case FieldShape::String:
            return std::holds_alternative<OptionShape::Str>(o.shape.value);
        case FieldShape::StringSlots:
            return std::holds_alternative<OptionShape::StrArr>(o.shape.value);
        case FieldShape::Inert:
            return false;
    }
    return false;
}

consteval bool rows_have_matching_shapes(std::span<const Option> rows) {
    for (const Option& o : rows) {
        if (!shape_agrees_with_type(o))
            return false;
    }
    return true;
}

static_assert(
    rows_have_matching_shapes(kSchema),
    "a schema row's OptionShape arm does not match its OptionType"
);
static_assert(
    rows_have_matching_shapes(kExtSchema),
    "an ext row's OptionShape arm does not match its OptionType"
);

consteval bool ext_rows_are_scalar() {
    for (const Option& o : kExtSchema) {
        if (type_width(o.type) == 0)
            return false;
    }
    return true;
}

static_assert(ext_rows_are_scalar(), "an ext row must be a fixed-width scalar type");

consteval bool ext_names_are_new() {
    for (const Option& e : kExtSchema) {
        for (const Option& o : kSchema) {
            if (ieq(e.name, o.name))
                return false;
        }
    }
    return true;
}

static_assert(ext_names_are_new(), "an ext row reuses a classic option name");

}

std::span<const Option> option_schema() {
    return kSchema;
}

std::span<const Option> option_schema_ext() {
    return kExtSchema;
}

}
