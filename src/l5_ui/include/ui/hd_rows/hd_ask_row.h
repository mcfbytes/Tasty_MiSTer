// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "app/hd/page_description.h"
#include "infra/seat.h"
#include "ui/ask_id.h"
#include "ui/row.h"

namespace mister::ui {

class HdAskRow final : public IRow {
    TASTY_SEAT_RESIDENT(Ui);

public:
    struct Spec {
        std::string_view label;
        std::span<const std::string_view> body;

        bool offered = false;

        RowIndex initial{1};

        decltype(app::hd::PageDescription::Row::value) value{};
        app::hd::RowTier tier = app::hd::RowTier::Place;

        std::optional<RowKey> key{};
    };

    explicit HdAskRow(const Spec& spec) noexcept : spec_(spec) {}

    bool shown(const RowView& cx) const override;
    std::optional<RowKey> key() const override;
    app::hd::PageDescription::Row describe(const RowView& cx) const override;
    Transition select(const RowCx& cx) override;

    [[nodiscard]] std::optional<bool> said(const PopupAnswer& answer);

    [[nodiscard]] AskId asked() const noexcept { return asked_; }

    void adopt(AskId ask) noexcept { asked_ = ask; }

private:
    Spec spec_;
    AskId asked_{};
};

}
