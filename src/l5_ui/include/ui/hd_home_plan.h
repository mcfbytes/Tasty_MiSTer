// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "app/hd/page_description.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/cores_entry.h"
#include "ui/footnote.h"
#include "ui/hd_rows/hd_row_plan.h"
#include "ui/hd_rows/state_row.h"
#include "ui/recent_row.h"
#include "ui/hd_rows/hd_push_row.h"
#include "ui/hd_rows/hd_separator_row.h"
#include "svc/types.h"

namespace mister::ui {

struct HdPlanInputs;
struct PageContext;

struct HdHomeState final {
    TASTY_SEAT_RESIDENT(Ui);

    explicit HdHomeState(const HdPlanInputs& in);
    HdHomeState(const HdHomeState&) = delete;
    HdHomeState& operator=(const HdHomeState&) = delete;

    class BrowseRow final : public IStateRow<HdHomeState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        app::hd::PageDescription::Row describe(
            const HdHomeState&,
            const RowView& cx
        ) const override;
        Transition select(HdHomeState&, const RowCx& cx) override;
    };

    class SetupRow final : public IStateRow<HdHomeState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        bool shown(const HdHomeState&, const RowView& cx) const override;
        app::hd::PageDescription::Row describe(
            const HdHomeState&,
            const RowView& cx
        ) const override;
        Transition select(HdHomeState&, const RowCx& cx) override;
    };

    struct NewController {
        svc::KeyHash key{};
        std::string name;
    };

    void scan_roster_(PageCall& at);
    CoresEntry cores_;
    std::optional<NewController> fresh_{};
    infra::Tally refusals_{};

    RecentLaunch launch_;
    bool has_any_ = false;
    enum class Gate : std::uint8_t { HasAny };

    [[nodiscard]] bool open(Gate) const noexcept { return has_any_; }
};

class HdHomePlan final : public HdRowPlan<HdHomeState> {
    TASTY_SEAT_RESIDENT(Ui);

public:
    Footnote row_footnote(RowIndex i, const PageView& at) const override;
    explicit HdHomePlan(const HdPlanInputs& in);
    HdHomePlan(const HdHomePlan&) = delete;
    HdHomePlan& operator=(const HdHomePlan&) = delete;
    PageId id() const override;

    PageFacts facts() const override;
    std::string_view title() const override;
    RowCount pinned() const noexcept override;
    bool remembers_focus() const noexcept override;

    bool hub_icons() const noexcept override {
        TASTY_SEAT_BODY(HdHomePlan);
        return true;
    }

    infra::Tally refusals() const noexcept override;
    std::optional<Transition> answer(const PopupAnswer& answer, PageCall& at) override;

    void refresh(PageCall& at) override;
    void on_focus_moved(PageCall& at) override;
};

}
