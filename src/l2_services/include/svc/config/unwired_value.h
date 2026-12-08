// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstdint>

#include "svc/config/setting_id.h"
#include "svc/config/setting_number.h"
#include "svc/config/setting_traits.h"

namespace mister::svc {

struct UnwiredValue {
    enum class Form : std::uint8_t { Number, Absent };
    SettingId id = SettingId::kCount;
    Form form = Form::Number;
    SettingNumber number{};
};

inline constexpr auto kUnwiredValues = std::to_array<UnwiredValue>({
    {.id = SettingId::VideoMode, .form = UnwiredValue::Form::Absent},
    {.id = SettingId::DviMode, .form = UnwiredValue::Form::Absent},
    {.id = SettingId::DirectVideo, .form = UnwiredValue::Form::Number, .number = SettingNumber{2}},
});

consteval bool unwired_values_name_wired_keys() {
    for (const UnwiredValue& u : kUnwiredValues)
        if (u.id == SettingId::kCount || traits_of(u.id).wired != Wired::Yes)
            return false;
    return true;
}

static_assert(
    unwired_values_name_wired_keys(),
    "kUnwiredValues lists values of WIRED keys; an unwired key is unwired whole"
);

}
