// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <string_view>
#include <type_traits>

#include "infra/fixed_str.h"
#include "svc/input/joy_plan.h"

namespace mister::svc::input {

struct MapBasis {
    static constexpr std::size_t kStemCap = 64;
    FixedStr<kStemCap, StrFit::Clip> core{};
    FixedStr<kStemCap, StrFit::Clip> conf{};
    JoyPlan plan{};

    [[nodiscard]] static MapBasis of(
        std::string_view core,
        bool front_end,
        const JoyPlan& plan,
        std::string_view conf = {}
    ) noexcept {
        MapBasis out{};
        if (front_end || core.empty())
            return out;
        (void)out.core.assign(core);
        (void)out.conf.assign(conf);
        out.plan = plan;
        return out;
    }

    friend bool operator==(const MapBasis&, const MapBasis&) = default;
};

static_assert(std::is_trivially_copyable_v<MapBasis>, "it crosses inside the device table");

}
