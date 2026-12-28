// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/load_choice_ask.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/page.h"
#include "ui/types.h"

namespace mister::ui {

struct PageContext;

class ChoiceListPage final : public Page {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit ChoiceListPage(PageContext& ctx);
    ChoiceListPage(const ChoiceListPage&) = delete;
    ChoiceListPage& operator=(const ChoiceListPage&) = delete;

    [[nodiscard]] bool empty() const noexcept { return choices_().empty(); }

    PageId id() const override {
        TASTY_SEAT_BODY(ChoiceListPage);
        return PageId::ChoiceList;
    }

    bool walk(PageWalk& out) const override;
    Transition handle(const UiEvent& ev) override;

    MenuMask mask() const override;

    void set_selection(RowIndex i) override {
        TASTY_SEAT_BODY(ChoiceListPage);
        sel_ = i;
    }

    RowIndex selection() const override {
        TASTY_SEAT_BODY(ChoiceListPage);
        return sel_;
    }

    infra::Tally refusals() const noexcept override {
        TASTY_SEAT_BODY(ChoiceListPage);
        return refusals_;
    }

private:
    [[nodiscard]] RowCount choices_() const noexcept;
    [[nodiscard]] RowIndex cancel_row_() const noexcept;

    void pick_(RowIndex row);

    PageContext& ctx_;
    app::LoadChoiceAsk ask_{};
    RowIndex sel_{};
    infra::Tally refusals_{};
};

}
