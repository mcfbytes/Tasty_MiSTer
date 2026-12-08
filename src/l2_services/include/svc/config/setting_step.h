// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <compare>
#include <cstdint>

namespace mister::svc {

struct SettingStep {
    std::int32_t v = 0;
    using affine_count = SettingStep;
    friend constexpr bool operator==(SettingStep, SettingStep) = default;
    friend constexpr auto operator<=>(SettingStep, SettingStep) = default;
};

}
