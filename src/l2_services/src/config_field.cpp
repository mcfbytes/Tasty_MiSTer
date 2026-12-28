// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/config_field.h"

#include <algorithm>
#include <bit>
#include <cstddef>
#include <span>
#include <variant>

#include "config_detail.h"

namespace mister::svc {

ConfigField::ConfigField(ConfigValues& snapshot, SettingId id) noexcept
    : field_(detail::field_of(snapshot, id)),
      row_(detail::option_at(detail::row_of(id))) {}

void ConfigField::store(std::uint32_t bits) noexcept {
    if (std::uint8_t* const* u8 = std::get_if<std::uint8_t*>(&field_)) {
        **u8 = static_cast<std::uint8_t>(bits);
    } else if (bool* const* flag = std::get_if<bool*>(&field_)) {
        **flag = static_cast<std::uint8_t>(bits) != 0;
    } else if (std::uint16_t* const* u16 = std::get_if<std::uint16_t*>(&field_)) {
        **u16 = static_cast<std::uint16_t>(bits);
    } else if (std::int16_t* const* i16 = std::get_if<std::int16_t*>(&field_)) {
        **i16 = static_cast<std::int16_t>(bits);
    } else if (std::int32_t* const* i32 = std::get_if<std::int32_t*>(&field_)) {
        **i32 = static_cast<std::int32_t>(bits);
    } else if (std::uint32_t* const* u32 = std::get_if<std::uint32_t*>(&field_)) {
        **u32 = bits;
    } else if (float* const* f32 = std::get_if<float*>(&field_)) {
        **f32 = std::bit_cast<float>(bits);
    }
}

void ConfigField::assign_string(std::string_view value) noexcept {

    const std::span<char>* text = std::get_if<std::span<char>>(&field_);
    if (text == nullptr)
        return;
    const std::size_t cap = std::min(
        static_cast<std::size_t>(row_.shape.as_str().max),
        text->size()
    );
    if (cap == 0)
        return;
    const std::span<char> window = text->first(cap);
    std::ranges::fill(window, '\0');
    std::ranges::copy(value.substr(0, cap - 1), window.begin());
}

void ConfigField::clear_slots() noexcept {
    const std::span<char[256]>* slots = std::get_if<std::span<char[256]>>(&field_);
    if (slots == nullptr)
        return;
    for (auto& slot : *slots)
        slot[0] = '\0';
}

void ConfigField::fill_first_empty_slot(std::string_view value) noexcept {
    const std::span<char[256]>* slots = std::get_if<std::span<char[256]>>(&field_);
    if (slots == nullptr)
        return;
    for (auto& slot : *slots) {
        if (slot[0] != '\0')
            continue;
        const std::span<char> window{slot};
        std::ranges::fill(window, '\0');
        std::ranges::copy(value.substr(0, window.size() - 1), window.begin());
        break;
    }
}

void ConfigField::clear_count() noexcept {
    if (const auto* list = std::get_if<std::span<std::uint32_t, 256>>(&field_))
        (*list)[0] = 0;
}

std::optional<ConfigField> ConfigField::next_element() noexcept {
    const auto* list = std::get_if<std::span<std::uint32_t, 256>>(&field_);
    if (list == nullptr)
        return std::nullopt;
    const std::uint32_t count = (*list)[0];

    if (static_cast<std::size_t>(count) + 1 >= list->size())
        return std::nullopt;
    const std::uint32_t pos = count + 1;
    (*list)[0] = pos;
    return ConfigField{FieldRef{&(*list)[pos]}, row_};
}

}
