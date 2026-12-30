// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "infra/fixed_str.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "svc/types.h"
#include "ui/hd_rows/hd_row_plan.h"
#include "ui/hd_rows/state_row.h"
#include "ui/hd_rows/hd_value_row.h"
#include "ui/text_entry_host.h"

namespace mister::app {
class CheatStore;
}

namespace mister::ui {

struct HdPlanInputs;
struct PageContext;

struct HdCheatsState final {
    TASTY_SEAT_RESIDENT(Ui);

    HdCheatsState() = default;
    HdCheatsState(const HdCheatsState&) = delete;
    HdCheatsState& operator=(const HdCheatsState&) = delete;

    static constexpr RowCount kCodesPerPage{48};

    class CountRow final : public IStateRow<HdCheatsState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        bool shown(const HdCheatsState&, const RowView& cx) const override;
        app::hd::PageDescription::Row describe(
            const HdCheatsState&,
            const RowView& cx
        ) const override;
        Transition select(HdCheatsState&, const RowCx& cx) override;
    };

    class CodeRow final : public IStateRow<HdCheatsState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit CodeRow(RowIndex at) noexcept : at_(at) {}

        app::hd::PageDescription::Row describe(
            const HdCheatsState&,
            const RowView& cx
        ) const override;
        Transition select(HdCheatsState&, const RowCx& cx) override;
        Transition step(HdCheatsState&, CycleDir dir, const RowCx& cx) override;

    private:
        RowIndex at_;
    };

    class FindRow final : public IStateRow<HdCheatsState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        bool shown(const HdCheatsState&, const RowView& cx) const override;
        app::hd::PageDescription::Row describe(
            const HdCheatsState&,
            const RowView& cx
        ) const override;
        Transition select(HdCheatsState&, const RowCx& cx) override;
    };

    class ClearFindRow final : public IStateRow<HdCheatsState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        bool shown(const HdCheatsState&, const RowView& cx) const override;
        app::hd::PageDescription::Row describe(
            const HdCheatsState&,
            const RowView& cx
        ) const override;
        Transition select(HdCheatsState&, const RowCx& cx) override;
    };

    class TurnRow final : public IStateRow<HdCheatsState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit TurnRow(bool forward) noexcept : forward_(forward) {}

        bool shown(const HdCheatsState&, const RowView& cx) const override;
        app::hd::PageDescription::Row describe(
            const HdCheatsState&,
            const RowView& cx
        ) const override;
        Transition select(HdCheatsState&, const RowCx& cx) override;

    private:
        bool forward_;
    };

    class AllOffRow final : public IStateRow<HdCheatsState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        bool shown(const HdCheatsState&, const RowView& cx) const override;
        app::hd::PageDescription::Row describe(
            const HdCheatsState&,
            const RowView& cx
        ) const override;
        Transition select(HdCheatsState&, const RowCx& cx) override;
    };

    [[nodiscard]] bool drawn_(const PageCall& at) const noexcept;
    void toggle_(RowIndex index, PageCall& at);
    void all_off_(PageCall& at);
    void turn_(bool forward);
    void publish_apply_(PageCall& at);
    void recount_();

    void apply_find_(std::string_view text);
    [[nodiscard]] bool more_() const noexcept;
    std::string title_;
    std::string count_text_;
    RowCount enabled_{};
    RowCount total_{};
    RowCount shown_{};
    std::vector<RowIndex> matches_;
    infra::FixedStr<32, infra::StrFit::Clip> filter_{};
    AskId find_ticket_{};
    bool filter_moved_ = false;
    bool no_match_ = false;
    RowIndex first_{};

    svc::Generation opens_seen_{};
    bool undrawn_ = false;
    bool none_ = true;
    infra::Tally refusals_{};
    enum class Gate : std::uint8_t { Empty, NoMatch };

    [[nodiscard]] bool open(Gate gate) const noexcept {
        return gate == Gate::Empty ? none_ : no_match_;
    }

    bool relist_ = false;
};

class HdCheatsPlan final : public HdRowPlan<HdCheatsState> {
    TASTY_SEAT_RESIDENT(Ui);

public:
    Footnote row_footnote(RowIndex i, const PageView& at) const override;
    static constexpr RowCount kCodesPerPage = HdCheatsState::kCodesPerPage;
    explicit HdCheatsPlan(const HdPlanInputs& in);
    HdCheatsPlan(const HdCheatsPlan&) = delete;
    HdCheatsPlan& operator=(const HdCheatsPlan&) = delete;
    PageId id() const override;
    std::string_view title() const override;
    RowCount pinned() const noexcept override;
    void refresh(PageCall& at) override;
    Transition on_tick(PageCall& at) override;
    infra::Tally refusals() const noexcept override;
    std::optional<Transition> answer(const PopupAnswer& answer, PageCall& at) override;

private:
    void after_row(PageCall& at) override;

    void rebuild_(PageCall& at);
    void list_from_first_(PageCall& at);
};

}
