// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <string_view>

#include "infra/byte_count.h"
#include "infra/fixed_str.h"
#include "infra/indexed_array.h"
#include "infra/seat.h"
#include "ui/types.h"

namespace mister::ui {

class ConfirmBody {
    TASTY_SEAT_RESIDENT(Ui);

public:
    static constexpr RowCount kMaxLines{5};
    using Line = infra::FixedStr<64, infra::StrFit::Clip>;

    [[nodiscard]] bool open_line(std::string_view text) noexcept;

    struct Piece {
        std::string_view text;
        std::string_view join{};
    };

    [[nodiscard]] bool extend(Piece piece) noexcept;

    [[nodiscard]] RowCount size() const noexcept { return used_; }

    [[nodiscard]] std::string_view line(RowIndex at) const noexcept;

private:
    infra::FixedStr<Line::kBufSize * kMaxLines.v, infra::StrFit::Reject> text_{};

    infra::IndexedArray<infra::ByteCount, kMaxLines.v, RowIndex> ends_{};
    RowCount used_{};
};

}
