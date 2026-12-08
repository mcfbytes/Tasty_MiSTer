// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/config/setting_traits.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

#include "config_detail.h"
#include "infra/ascii.h"
#include "infra/message_sum.h"
#include "svc/config.h"
#include "svc/config/setting_id.h"

namespace mister::svc {
namespace {

[[nodiscard]] constexpr detail::RowId row_of(SettingId id) noexcept {
    const std::size_t i = infra::ordinal(id);
    return i < kNumIniOptions ? detail::RowId::classic(i)
                              : detail::RowId::extension(i - kNumIniOptions);
}

consteval bool trait_names_match_the_schema() {
    for (std::size_t i = 0; i < kSettingCount; ++i) {
        const SettingTraits& t = kSettingTraits[i];
        if (!infra::ieq(t.ini_key, detail::option_at(row_of(t.id)).name))
            return false;
    }
    return true;
}

static_assert(
    trait_names_match_the_schema(),
    "SettingId order drifted from kSchema + kExtSchema: row i must name schema row i"
);

consteval bool sentinel_defaults_agree() {
    for (const SettingTraits& t : kSettingTraits) {
        const bool sentinel = detail::option_at(row_of(t.id)).sentinel_default;
        if (sentinel != (t.default_kind == DefaultKind::Sentinel))
            return false;
    }
    return true;
}

static_assert(
    sentinel_defaults_agree(),
    "DefaultKind::Sentinel is exactly the schema's sentinel_default rows"
);

[[nodiscard]] constexpr ValueShape shape_of(OptionType t) noexcept {
    switch (t) {
        case OptionType::U8:
        case OptionType::U16:
        case OptionType::U32:
        case OptionType::I32:
        case OptionType::I8:
        case OptionType::I16:
            return ValueShape::Integer;
        case OptionType::Hex8:
        case OptionType::Hex16:
        case OptionType::Hex32:
            return ValueShape::Hex;
        case OptionType::F32:
            return ValueShape::Decimal;
        case OptionType::Str:
            return ValueShape::Text;
        case OptionType::Array:
        case OptionType::Hex32Arr:
        case OptionType::StrArr:
            return ValueShape::List;
    }
    return ValueShape::Text;
}

consteval bool shapes_agree_with_the_schema() {
    for (const SettingTraits& t : kSettingTraits)
        if (t.shape != shape_of(detail::option_at(row_of(t.id)).type))
            return false;
    return true;
}

static_assert(shapes_agree_with_the_schema(), "SettingTraits::shape restates the schema's type");

}

const Option& option_of(SettingId id) noexcept {
    return detail::option_at(row_of(id));
}

std::optional<SettingId> setting_named(std::string_view ini_key) noexcept {
    for (const SettingTraits& t : kSettingTraits) {
        if (infra::ieq(t.ini_key, ini_key))
            return t.id;
    }
    return std::nullopt;
}

}
