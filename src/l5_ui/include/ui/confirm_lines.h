// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <concepts>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "infra/seat.h"
#include "ui/confirm_body.h"
#include "ui/types.h"

namespace mister::ui {

class ConfirmLines {
    TASTY_SEAT_RESIDENT(Ui);

public:
    ConfirmLines() noexcept = default;

    template <class Table>
        requires std::convertible_to<const Table&, std::span<const std::string_view>>
    ConfirmLines(const Table& table) noexcept : lines_(std::span<const std::string_view>{table}) {}

    ConfirmLines(const ConfirmBody& built) noexcept : lines_(built) {}

    ConfirmLines(std::vector<std::string> built) noexcept
        : lines_(static_cast<std::vector<std::string>&&>(built)) {}

    [[nodiscard]] RowCount size() const noexcept;

    [[nodiscard]] std::string_view operator[](RowIndex at) const noexcept;

private:
    using Lines = std::
        variant<std::span<const std::string_view>, ConfirmBody, std::vector<std::string>>;
    static_assert(std::variant_size_v<Lines> == 3, "a table, a body, or lines built at run time");
    Lines lines_{};
};

}
