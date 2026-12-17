// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/config/setting_read.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <span>
#include <string_view>

#include "infra/byte_view.h"
#include "infra/endian.h"
#include "svc/config.h"
#include "svc/config/setting_traits.h"
#include "svc/config_snapshot.h"

namespace mister::svc {
namespace {

constexpr int kHexRadix = 16;
constexpr std::size_t kHexDigitsMax = 8;
constexpr std::string_view kHexPrefix = "0x";

constinit const ConfigValues kBuiltIn{};

template <class T>
T load_at(std::span<const std::byte> field) noexcept {
    return infra::load_native<T>(field.first<sizeof(T)>());
}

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

SettingValue text_in(std::span<const std::byte> field, std::size_t cap) noexcept {
    std::array<char, kSettingValueTextMax> buf{};
    std::size_t n = 0;
    const std::size_t room = std::min(cap, buf.size());
    for (; n < room; ++n) {
        const char c = std::to_integer<char>(field[n]);
        if (c == '\0')
            break;
        buf[n] = c;
    }
    return SettingValue::text(std::string_view{buf.data(), n}).value_or(SettingValue{});
}

std::span<const std::byte> field_of(const ConfigValues& values, SettingId id) noexcept {
    return infra::bytes_of(values).subspan(option_of(id).offset);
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
    const std::span<const std::byte> field = field_of(values, id);
    switch (row.type) {
        case OptionType::U8:
            return SettingValue::number(SettingNumber{load_at<std::uint8_t>(field)});
        case OptionType::U16:
        case OptionType::Hex16:
            return SettingValue::number(SettingNumber{load_at<std::uint16_t>(field)});
        case OptionType::Hex8:
            return SettingValue::number(SettingNumber{load_at<std::uint8_t>(field)});
        case OptionType::U32:
            return SettingValue::number(SettingNumber::saturated(load_at<std::uint32_t>(field)));
        case OptionType::I32:
            return SettingValue::number(SettingNumber{load_at<std::int32_t>(field)});
        case OptionType::I8:
            return SettingValue::number(SettingNumber{load_at<std::int8_t>(field)});
        case OptionType::I16:
            return SettingValue::number(SettingNumber{load_at<std::int16_t>(field)});
        case OptionType::Hex32:
            return hex_text_of(load_at<std::uint32_t>(field));
        case OptionType::F32:
            return SettingValue::number(SettingNumber::of_units(load_at<float>(field)));
        case OptionType::Str:
            return text_in(field, static_cast<std::size_t>(row.shape.as_str().max));
        case OptionType::Array:
        case OptionType::Hex32Arr:
            return SettingValue::number(SettingNumber::saturated(load_at<std::uint32_t>(field)));
        case OptionType::StrArr: {
            const OptionShape::StrArr& slots = row.shape.as_strarr();
            std::int64_t count = 0;
            for (std::int64_t n = 0; n < slots.slots; ++n) {
                if (field[static_cast<std::size_t>(n * slots.max)] != std::byte{0})
                    ++count;
            }
            return SettingValue::number(SettingNumber::saturated(count));
        }
    }
    return SettingValue{};
}

std::optional<SettingValue> setting_entry_in(
    const ConfigValues& values,
    SettingId id,
    SettingEdit::EntryIndex entry
) {
    const std::size_t index = entry.row();
    const Option& row = option_of(id);
    const std::span<const std::byte> field = field_of(values, id);
    switch (row.type) {
        case OptionType::Array:
        case OptionType::Hex32Arr: {
            const std::size_t count = load_at<std::uint32_t>(field);
            if (index >= count)
                return std::nullopt;
            const std::size_t at = (index + 1) * sizeof(std::uint32_t);
            return hex_text_of(load_at<std::uint32_t>(field.subspan(at)));
        }
        case OptionType::StrArr: {
            const OptionShape::StrArr& slots = row.shape.as_strarr();
            const auto item = static_cast<std::size_t>(slots.max);
            std::size_t seen = 0;
            for (std::int64_t n = 0; n < slots.slots; ++n) {
                const std::span<const std::byte> slot = field.subspan(
                    static_cast<std::size_t>(n) * item
                );
                if (slot[0] == std::byte{0})
                    continue;
                if (seen++ == index)
                    return text_in(slot, item);
            }
            return std::nullopt;
        }
        case OptionType::U8:
        case OptionType::U16:
        case OptionType::U32:
        case OptionType::I32:
        case OptionType::Str:
        case OptionType::I8:
        case OptionType::I16:
        case OptionType::Hex8:
        case OptionType::Hex16:
        case OptionType::Hex32:
        case OptionType::F32:
            return std::nullopt;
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
