// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/settings/structured_field.h"

#include <algorithm>

#include "infra/hex_text.h"
#include "infra/parse_int.h"

namespace mister::ui {
namespace {

constexpr std::string_view kHexPrefix = "0x";

}

void StructuredField::load(std::string_view token) noexcept {
    const std::optional<std::int32_t> n = infra::parse_int<std::int32_t>(token);
    if (!n)
        return;
    const svc::SettingNumber read{*n};
    if (low <= read && read <= high)
        value = read;
}

void StructuredField::step_by(CycleDir dir) noexcept {
    const svc::SettingNumber moved = dir == CycleDir::Next ? value + step : value - step;
    if (!words.empty()) {
        value = moved > high ? low : (moved < low ? high : moved);
    } else {
        value = std::clamp(moved, low, high);
    }
}

std::string StructuredField::ini_text() const {
    if (hex)
        return infra::HexText::zero_padded(value.id16().value_or(std::uint16_t{})).c_str();
    return std::string{value.decimal_text().view()};
}

std::string StructuredField::shown_text() const {
    if (!words.empty())
        return std::string{word()};
    if (hex)
        return std::string{kHexPrefix} + ini_text();
    return ini_text();
}

std::string_view StructuredField::word() const noexcept {
    if (words.empty())
        return {};
    return words[std::min(words.size() - 1, value.count())];
}

}
