// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "infra/byte_count.h"
#include "infra/seat.h"
#include "ui/types.h"

namespace mister::ui {

class DocText {
    TASTY_SEAT_RESIDENT(Ui);

public:
    enum class Format : std::uint8_t { Plain, Markdown };

    enum class LineKind : std::uint8_t { Text, Heading, Bullet, Code, Blank };

    struct Line {
        LineKind kind = LineKind::Text;
        std::string text;
    };

    static constexpr infra::ByteCount kWrapBytes{72};

    [[nodiscard]] static Format format_of(std::string_view rel) noexcept;

    struct Page {
        std::vector<Line> lines;
        std::string_view taken;
    };

    [[nodiscard]] static std::vector<Line> lay_out(
        std::string_view bytes,
        Format format,
        bool ends
    );

    [[nodiscard]] static Page lay_out_page(
        std::string_view bytes,
        Format format,
        bool ends,
        RowCount max_lines
    );

    [[nodiscard]] static infra::ByteCount consumed(std::string_view bytes, bool ends) noexcept;
};

}
