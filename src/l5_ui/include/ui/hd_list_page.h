// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>

#include "app/hd/page_description.h"
#include "infra/indexed_array.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/hd_plan.h"
#include "ui/page.h"
#include "ui/page_arg.h"
#include "ui/types.h"
#include "svc/types.h"

namespace mister::ui {

class HdFocusMemory;

class HdListPage final : public Page, public IMaskRebuild {
    TASTY_SEAT_RESIDENT(Ui);

public:
    HdListPage(std::unique_ptr<IHdPlan> plan, PageArg push_arg, const PageView& at);

    PageId id() const override;
    void on_exit(PageCall& at) noexcept override;

    PageFacts facts() const override;

    bool walk(PageWalk& out, const PageView& at) const override;

    bool describe_hub(app::hd::PageDescription& out, const PageView& at) const override;
    Transition handle(const UiEvent& ev, PageCall& at) override;

    std::optional<Transition> on_answer(const PopupAnswer& answer, PageCall& at) override;
    [[nodiscard]] AskId held_ask() const noexcept;
    void hold_ask(AskId ask) noexcept;
    void on_facts(PageCall& at) override;

    infra::OptRef<IMaskRebuild> mask_rebuild() override;
    void rebuild(const proto::ItemTable& table, const BuildEnv& env, PageCall& at) override;
    proto::SubmenuNo page() const noexcept override;

    MenuMask mask(const PageView& at) const override;
    void set_selection(RowIndex i, PageCall& at) override;
    RowIndex selection() const override;

    std::optional<TierRun> tier_run(RowIndex row, const PageView& at) const override;

    [[nodiscard]] bool empty(const PageView& at) const;
    infra::Tally refusals() const noexcept override;
    ConnectDemand connect_demand() const override;
    app::StatusDemand status_demand() const override;

    Transition on_tick(PageCall& at) override;
    bool holds_live_script() const override;
    bool bt_pairing_active() const override;

    static constexpr RowCount kMaxRows = menu_mask_rows();

private:
    friend struct HdListPageTestAccess;

    struct PageRows {
        RowCount body{};
        RowCount pinned{};
        RowCount dropped{};

        [[nodiscard]] RowCount addressed() const noexcept { return body + pinned; }

        [[nodiscard]] RowIndex end() const noexcept { return row_after(addressed()); }
    };

    template <std::size_t Extent>
    struct RowSet {
        infra::IndexedArray<RowIndex, Extent, RowIndex> at{};
        RowCount n{};

        void add(RowIndex r) noexcept {
            if (n < RowCount::truncating(Extent))
                at[row_after(n)] = r;
            n += kOneRow;
        }

        [[nodiscard]] RowIndex operator[](RowIndex i) const noexcept { return at[i]; }
    };

    [[nodiscard]] PageRows page_rows_() const;

    [[nodiscard]] RowIndex plan_row_(const PageRows& s, RowIndex page_row) const;
    [[nodiscard]] bool shown_(const PageRows& s, RowIndex page_row, const PageView& at) const;
    [[nodiscard]] bool focusable_(RowIndex page_row, const PageView& at) const;
    [[nodiscard]] std::optional<RowIndex> first_focusable_from_(
        RowIndex page_row,
        const PageView& at
    ) const;
    [[nodiscard]] std::optional<RowIndex> recalled_(const PageView& at) const;
    [[nodiscard]] std::optional<RowIndex> preferred_(const PageView& at) const;

    struct Window {
        infra::IndexedArray<RowIndex, app::hd::PageDescription::kMaxRows, RowIndex> page_row{};
        RowCount count{};
        RowCount pinned{};
        RowIndex first{};
        RowCount total{};
    };

    [[nodiscard]] Window window_(RowIndex prev_first, const PageView& at) const;
    void focus_(RowIndex i, PageCall& at);

    void refocus_(PageCall& at);

    std::unique_ptr<IHdPlan> plan_;
    PageArg push_arg_;
    RowIndex sel_{};
    infra::Tally refusals_{};
};

}
