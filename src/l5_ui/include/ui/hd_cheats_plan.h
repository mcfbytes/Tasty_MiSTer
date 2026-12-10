// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "infra/fixed_str.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "svc/types.h"
#include "ui/hd_plan.h"
#include "ui/hd_rows/hd_gated_row.h"
#include "ui/hd_rows/hd_value_row.h"
#include "ui/text_entry_host.h"

namespace mister::app {
class CheatStore;
}

namespace mister::ui {

struct HdPlanInputs;
struct PageContext;

class HdCheatsPlan final : public IHdPlan {
    TASTY_SEAT_RESIDENT(Ui);

public:
    static constexpr RowCount kCodesPerPage{48};

    explicit HdCheatsPlan(const HdPlanInputs& in);
    HdCheatsPlan(const HdCheatsPlan&) = delete;
    HdCheatsPlan& operator=(const HdCheatsPlan&) = delete;

    PageId id() const override;
    std::string_view title() const override;
    std::span<const std::reference_wrapper<IRow>> rows() const override;
    RowCount pinned() const noexcept override;
    Footnote footnote(const IRow& focused) const override;
    Transition on_tick() override;
    infra::Tally refusals() const noexcept override;
    [[nodiscard]] infra::Tally commands_published() const noexcept;

private:
    class CountRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit CountRow(const HdCheatsPlan& plan) noexcept : plan_(plan) {}

        bool shown() const override;
        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;

    private:
        const HdCheatsPlan& plan_;
    };

    class CodeRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        CodeRow(HdCheatsPlan& plan, RowIndex at) noexcept : plan_(plan), at_(at) {}

        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;
        Transition step(CycleDir dir, const RowCx& cx) override;

    private:
        HdCheatsPlan& plan_;
        RowIndex at_;
    };

    class FindRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit FindRow(HdCheatsPlan& plan) noexcept : plan_(plan) {}

        bool shown() const override;
        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;

    private:
        HdCheatsPlan& plan_;
    };

    class ClearFindRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit ClearFindRow(HdCheatsPlan& plan) noexcept : plan_(plan) {}

        bool shown() const override;
        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;

    private:
        HdCheatsPlan& plan_;
    };

    class FindHost final : public ITextEntryHost {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit FindHost(HdCheatsPlan& plan) noexcept : plan_(plan) {}

        Transition on_entered(const TextEntryResult& result) override;

    private:
        HdCheatsPlan& plan_;
    };

    class TurnRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        TurnRow(HdCheatsPlan& plan, bool forward) noexcept : plan_(plan), forward_(forward) {}

        bool shown() const override;
        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;

    private:
        HdCheatsPlan& plan_;
        bool forward_;
    };

    class AllOffRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit AllOffRow(HdCheatsPlan& plan) noexcept : plan_(plan) {}

        bool shown() const override;
        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;

    private:
        HdCheatsPlan& plan_;
    };

    void rebuild_();
    void toggle_(RowIndex at);
    void all_off_();
    void turn_(bool forward);
    void publish_apply_();
    void recount_();

    void apply_find_(std::string_view text);
    [[nodiscard]] bool more_() const noexcept;

    PageContext& ctx_;
    infra::OptRef<app::CheatStore> store_;
    std::string title_;
    std::string count_text_;
    RowCount enabled_{};
    RowCount total_{};
    RowCount shown_{};
    std::vector<RowIndex> matches_;
    infra::FixedStr<32, infra::StrFit::Clip> filter_{};
    bool filter_moved_ = false;
    bool no_match_ = false;
    RowIndex first_{};

    svc::Generation opens_seen_{};
    bool none_ = true;
    infra::Tally refusals_{};
    infra::Tally published_{};
    CountRow count_row_{*this};
    HdValueRow empty_row_{HdValueRow::Spec{.label = "No cheats loaded", .value = {}}};
    HdGatedRow empty_gate_{empty_row_, none_};
    HdValueRow no_match_row_{HdValueRow::Spec{.label = "No code matches", .value = {}}};
    HdGatedRow no_match_gate_{no_match_row_, no_match_};
    FindHost find_host_{*this};
    FindRow find_row_{*this};
    ClearFindRow clear_row_{*this};
    TurnRow prev_row_{*this, false};
    TurnRow more_row_{*this, true};
    AllOffRow all_off_row_{*this};
    std::vector<CodeRow> codes_;
    std::vector<std::reference_wrapper<IRow>> refs_;
};

}
