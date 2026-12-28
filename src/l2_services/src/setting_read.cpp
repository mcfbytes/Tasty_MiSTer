// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/config/setting_read.h"

#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <cstddef>
#include <span>
#include <string_view>
#include <variant>

#include "config_detail.h"
#include "svc/config.h"
#include "svc/config/setting_traits.h"
#include "svc/config_snapshot.h"

namespace mister::svc {
namespace {

constexpr int kHexRadix = 16;
constexpr std::size_t kHexDigitsMax = 8;
constexpr std::string_view kHexPrefix = "0x";

constinit const ConfigValues kBuiltIn{};

SettingValue hex_text_of(std::uint32_t n) noexcept {
    std::array<char, kHexPrefix.size() + kHexDigitsMax> buf{};
    std::copy(kHexPrefix.begin(), kHexPrefix.end(), buf.begin());
    const auto [end, ec] = std::to_chars(
        buf.data() + kHexPrefix.size(),
        buf.data() + buf.size(),
        n,
        kHexRadix
    );
    (void)ec;
    return SettingValue::text(std::string_view{buf.data(), end}).value_or(SettingValue{});
}

SettingValue text_in(std::span<const char> field, std::size_t cap) noexcept {
    const std::string_view all{field.data(), std::min({cap, field.size(), kSettingValueTextMax})};
    return SettingValue::text(all.substr(0, all.find('\0'))).value_or(SettingValue{});
}

}

SettingForm setting_form_of(SettingId id) noexcept {
    switch (option_of(id).type) {
        case OptionType::U8:
        case OptionType::U16:
        case OptionType::U32:
        case OptionType::I32:
        case OptionType::I8:
        case OptionType::I16:
        case OptionType::Hex8:
        case OptionType::Hex16:
        case OptionType::F32:
            return SettingForm::Number;
        case OptionType::Str:
        case OptionType::Hex32:
            return SettingForm::Text;
        case OptionType::Array:
        case OptionType::Hex32Arr:
        case OptionType::StrArr:
            return SettingForm::List;
    }
    return SettingForm::Number;
}

SettingValue setting_value_in(const ConfigValues& values, SettingId id) {
    const Option& row = option_of(id);
    const FieldView field = detail::field_of(values, id);

    const std::uint32_t bits = detail::stored_bits(field);
    switch (row.type) {
        case OptionType::U8:
        case OptionType::Hex8:
            return SettingValue::number(SettingNumber{static_cast<std::uint8_t>(bits)});
        case OptionType::U16:
        case OptionType::Hex16:
            return SettingValue::number(SettingNumber{static_cast<std::uint16_t>(bits)});
        case OptionType::U32:
            return SettingValue::number(SettingNumber::saturated(bits));
        case OptionType::I32:
            return SettingValue::number(SettingNumber{static_cast<std::int32_t>(bits)});
        case OptionType::I8:
            return SettingValue::number(SettingNumber{static_cast<std::int8_t>(bits)});
        case OptionType::I16:
            return SettingValue::number(SettingNumber{static_cast<std::int16_t>(bits)});
        case OptionType::Hex32:
            return hex_text_of(bits);
        case OptionType::F32:
            return SettingValue::number(SettingNumber::of_units(std::bit_cast<float>(bits)));
        case OptionType::Str:
            if (const auto* text = std::get_if<std::span<const char>>(&field))
                return text_in(*text, static_cast<std::size_t>(row.shape.as_str().max));
            break;
        case OptionType::Array:
        case OptionType::Hex32Arr:
            if (const auto* list = std::get_if<std::span<const std::uint32_t, 256>>(&field))
                return SettingValue::number(SettingNumber::saturated((*list)[0]));
            break;
        case OptionType::StrArr:
            if (const auto* slots = std::get_if<std::span<const char[256]>>(&field)) {
                std::size_t count = 0;
                for (const auto& slot : *slots)
                    count += slot[0] != '\0' ? 1U : 0U;
                return SettingValue::number(SettingNumber::saturated(count));
            }
            break;
    }
    return SettingValue{};
}

std::optional<SettingValue> setting_entry_in(
    const ConfigValues& values,
    SettingId id,
    SettingEdit::EntryIndex entry
) {
    const std::size_t index = entry.row();
    const FieldView field = detail::field_of(values, id);
    if (const auto* list = std::get_if<std::span<const std::uint32_t, 256>>(&field)) {
        if (index >= (*list)[0] || index + 1 >= list->size())
            return std::nullopt;
        return hex_text_of((*list)[index + 1]);
    }
    if (const auto* slots = std::get_if<std::span<const char[256]>>(&field)) {
        std::size_t seen = 0;
        for (const auto& slot : *slots) {
            if (slot[0] == '\0')
                continue;
            if (seen++ == index)
                return text_in(slot, sizeof(slot));
        }
    }
    return std::nullopt;
}

SettingValue setting_value_in(const ConfigSnapshot& snapshot, SettingId id) {
    return setting_value_in(snapshot.values(), id);
}

std::optional<SettingValue> setting_entry_in(
    const ConfigSnapshot& snapshot,
    SettingId id,
    SettingEdit::EntryIndex entry
) {
    return setting_entry_in(snapshot.values(), id, entry);
}

SettingValue setting_built_in(SettingId id) {
    return setting_value_in(kBuiltIn, id);
}

}
