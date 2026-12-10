// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>

#include "infra/decimal_text.h"
#include "infra/json_out.h"

namespace mister::app::hd {

struct HdFrameRate {
    std::uint8_t v = 0;

    [[nodiscard]] static constexpr HdFrameRate per_second(std::uint8_t frames) noexcept {
        return HdFrameRate{frames};
    }

    [[nodiscard]] constexpr HdFrameRate paced() const noexcept {
        return v == 0 ? HdFrameRate{1} : *this;
    }

    [[nodiscard]] constexpr std::chrono::nanoseconds period() const noexcept {
        return std::chrono::nanoseconds{std::chrono::seconds{1}} / paced().v;
    }

    [[nodiscard]] infra::DecimalText text() const noexcept { return infra::DecimalText{v}; }

    friend constexpr void json_field(
        infra::JsonOut& o,
        infra::JsonName key,
        HdFrameRate r
    ) noexcept {
        o.field(key, r.v);
    }

    friend constexpr bool operator==(HdFrameRate, HdFrameRate) noexcept = default;
};

inline constexpr HdFrameRate kHdDefaultFrameRate = HdFrameRate::per_second(10);

}
