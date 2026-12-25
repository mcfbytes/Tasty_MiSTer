// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "app/cheat_row.h"
#include "app/link_tx_channel.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "os/clock.h"
#include "ui/list_view.h"
#include "ui/scroll_line.h"
#include "ui/osd_tree.h"
#include "ui/page.h"
#include "svc/types.h"

namespace mister::app {
class CheatStore;
}

namespace mister::ui {

[[nodiscard]] std::string cheat_row_text(const app::CheatRow& row);

struct CheatCursor {
    TASTY_SEAT_RESIDENT(Ui);

    svc::Generation opens{};
    RowIndex row{};
};

class CheatsPage final : public Page {
    TASTY_SEAT_RESIDENT(Ui);

public:
    CheatsPage(app::CheatStore& store, CheatCursor& cursor) noexcept;

    PageId id() const override {
        TASTY_SEAT_BODY(CheatsPage);
        return PageId::Cheats;
    }

    void on_enter(PageContext& ctx) override;

    PageFacts facts() const override;

    [[nodiscard]] std::string title_text() const;

    bool walk(PageWalk& out) const override;
    Transition handle(const UiEvent& ev) override;
    Transition on_tick(PageContext& ctx) override;

    MenuMask mask() const override {
        TASTY_SEAT_BODY(CheatsPage);
        return MenuMask{};
    }

    RowIndex selection() const override {
        TASTY_SEAT_BODY(CheatsPage);
        return view_.viewport().selected;
    }

    infra::Tally refusals() const noexcept override {
        TASTY_SEAT_BODY(CheatsPage);
        return refusals_;
    }

private:
    void refresh_();

    bool navigate_(const UiEvent& ev);
    void publish_apply_();

    [[nodiscard]] std::optional<ScrollLine> scroll_line_() const;

    os::RawMonotonicClock::time_point now_() const noexcept {
        return clock_ ? clock_->now() : os::RawMonotonicClock::time_point{};
    }

    app::CheatStore* store_;
    CheatCursor& cursor_;
    infra::OptRef<app::LinkTxChannel<SeatTag::Ui>> link_tx_{};
    std::vector<app::CheatRow> rows_;
    ListView<app::CheatRow> view_;
    svc::Generation opens_seen_{};
    infra::OptRef<const os::IClock> clock_{};
    os::RawMonotonicClock::time_point redrawn_{};
    OsdTree tree_ = OsdTree::Classic;
    infra::Tally refusals_{};
};

}
