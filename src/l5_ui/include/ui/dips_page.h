// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include "app/dip_cell.h"
#include "app/link_tx_channel.h"
#include "app/hd/page_description.h"
#include "app/ui_request_ring.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/osd_renderer.h"
#include "ui/page.h"
#include "svc/types.h"

namespace mister::ui {

[[nodiscard]] std::string dip_row_text(const app::DipLabels::Row& row, proto::DipChoice current);

class DipsPage final : public Page {
    TASTY_SEAT_RESIDENT(Ui);

public:
    static constexpr PageId kId = PageId::ArcadeDip;

    explicit DipsPage(const app::DipTable& table) noexcept : table_(&table) {}

    PageId id() const override {
        TASTY_SEAT_BODY(DipsPage);
        return kId;
    }

    void on_enter(PageContext& ctx) override;

    bool walk(PageWalk& out) const override;
    Transition handle(const UiEvent& ev) override;

    MenuMask mask() const override {
        TASTY_SEAT_BODY(DipsPage);
        return dense_mask(reset_row().before() + kOneRow);
    }

    void set_selection(RowIndex i) override {
        TASTY_SEAT_BODY(DipsPage);
        sel_ = i;
        track_viewport();
    }

    RowIndex selection() const override {
        TASTY_SEAT_BODY(DipsPage);
        return sel_;
    }

    infra::Tally refusals() const noexcept override {
        TASTY_SEAT_BODY(DipsPage);
        return refusals_;
    }

private:
    RowIndex reset_row() const noexcept { return row_after(RowCount::of(table_->labels.count)); }

    void save_dips();
    template <class A>
    void push_op(const A& op);
    void track_viewport() noexcept;

    [[nodiscard]] std::optional<Glyph> leftchar_of(RowIndex at, RowCount height) const noexcept;

    const app::DipTable* table_;
    infra::OptRef<app::UiRequestRing> asks_{};
    infra::OptRef<app::LinkTxChannel<SeatTag::Ui>> link_tx_{};
    RowIndex sel_{};
    RowIndex first_row_{};
    infra::Tally refusals_{};
};

}
