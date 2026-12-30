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

    DipsPage() = default;

    PageId id() const override {
        TASTY_SEAT_BODY(DipsPage);
        return kId;
    }

    void on_enter(PageCall& at) override;

    bool walk(PageWalk& out, const PageView& at) const override;
    Transition handle(const UiEvent& ev, PageCall& at) override;

    MenuMask mask(const PageView& at) const override {
        TASTY_SEAT_BODY(DipsPage);
        return dense_mask(reset_row(at).before() + kOneRow);
    }

    void set_selection(RowIndex i, PageCall& at) override {
        TASTY_SEAT_BODY(DipsPage);
        sel_ = i;
        track_viewport(at);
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
    RowIndex reset_row(const PageView& at) const noexcept {
        return row_after(RowCount::of(at.menu.dips.labels.count));
    }

    void save_dips(PageCall& at);
    template <class A>
    void push_op(const A& op, PageCall& at);
    void track_viewport(PageCall& at) noexcept;

    [[nodiscard]] std::optional<Glyph> leftchar_of(RowIndex at, RowCount height) const noexcept;
    RowIndex sel_{};
    RowIndex first_row_{};
    infra::Tally refusals_{};
};

}
