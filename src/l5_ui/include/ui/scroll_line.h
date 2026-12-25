// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstddef>
#include <optional>
#include <string_view>

#include "app/info_span.h"
#include "infra/fixed_str.h"
#include "proto/types.h"

namespace mister::ui {

struct ScrollLine {
    static constexpr proto::OsdColCount kFullWidth{30};
    static constexpr proto::OsdColCount kMargin{2};

    struct Frame {
        proto::OsdRow row{};
        FixedStr<4, StrFit::Clip> head{};
        FixedStr<32, StrFit::Clip> window{};
        app::InfoSpan shift{};
        proto::OsdColCount cells{};
    };

    std::string_view head;
    std::string_view name;
    proto::OsdColCount max_len = kFullWidth;
};

[[nodiscard]] constexpr bool scrolls(const ScrollLine& line) noexcept {
    const auto cells = [](std::string_view text) {
        return proto::OsdColCount::saturating(text.size());
    };
    return !line.name.empty()
        && cells(line.head) + ScrollLine::kMargin + cells(line.name) > line.max_len;
}

[[nodiscard]] std::optional<ScrollLine::Frame> scrolled_name(
    const ScrollLine& line,
    proto::OsdRow row,
    std::chrono::nanoseconds held
) noexcept;

}
