// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "infra/seat.h"
#include "ui/ask_id.h"
#include "ui/confirm_body.h"
#include "ui/confirm_lines.h"
#include "ui/page.h"

namespace mister::ui {

class ConfirmPage final : public Page {
    TASTY_SEAT_RESIDENT(Ui);

public:
    enum class Unasked : std::uint8_t { AnyKeyPops, CloseAll, Leave, ShowConsole };

    struct Spec {
        std::string title{};
        ConfirmLines body{};
        std::span<const std::string_view> choices;
        AskId ask{};
        Unasked unasked = Unasked::AnyKeyPops;

        RowIndex initial{};
    };

    explicit ConfirmPage(Spec spec) noexcept : spec_(std::move(spec)), sel_{spec_.initial} {}

    PageId id() const override {
        TASTY_SEAT_BODY(ConfirmPage);
        return PageId::Confirm;
    }

    bool walk(PageWalk& out, const PageView& at) const override;

    Transition handle(const UiEvent& ev, PageCall& at) override;
    std::optional<PopupAnswer> take_answer() override;

    MenuMask mask(const PageView&) const override {
        TASTY_SEAT_BODY(ConfirmPage);
        const RowCount n = RowCount::truncating(spec_.choices.size());
        if (n >= menu_mask_rows())
            return MenuMask{};
        return dense_mask(n);
    }

    void set_selection(RowIndex i, PageCall&) override {
        TASTY_SEAT_BODY(ConfirmPage);
        sel_ = i;
    }

    RowIndex selection() const override {
        TASTY_SEAT_BODY(ConfirmPage);
        return sel_;
    }

private:
    Spec spec_;
    RowIndex sel_{};
    std::optional<ConfirmAnswer> answer_{};
};

}
