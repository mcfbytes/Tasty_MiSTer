// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <span>
#include <string_view>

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

    ConfirmBody() = default;

    ConfirmBody(const ConfirmBody&) = delete;
    ConfirmBody& operator=(const ConfirmBody&) = delete;

    void clear() noexcept;

    [[nodiscard]] bool open_line(std::string_view text) noexcept;

    struct Piece {
        std::string_view text;
        std::string_view join{};
    };

    [[nodiscard]] bool extend(Piece piece) noexcept;
    [[nodiscard]] std::span<const std::string_view> lines() const noexcept;

private:
    infra::FixedStr<Line::kBufSize * kMaxLines.v, infra::StrFit::Reject> text_{};
    infra::IndexedArray<std::string_view, kMaxLines.v, RowIndex> lines_{};
    RowCount used_{};
};

}
