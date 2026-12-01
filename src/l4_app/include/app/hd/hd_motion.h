// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>

#include "app/hd/page_description.h"

namespace mister::app::hd {

struct HdMotion {

    static constexpr std::chrono::milliseconds kTick{50};

    std::chrono::milliseconds since{};

    [[nodiscard]] static constexpr HdMotion after(std::chrono::nanoseconds elapsed) noexcept {
        return HdMotion{std::chrono::floor<std::chrono::milliseconds>(
            elapsed < std::chrono::nanoseconds{} ? std::chrono::nanoseconds{} : elapsed
        )};
    }

    friend constexpr bool operator==(HdMotion, HdMotion) = default;
};

[[nodiscard]] constexpr bool hd_page_moves(const PageDescription& page) noexcept {
    return page.shape == PageDescription::Shape::Loading;
}

}
