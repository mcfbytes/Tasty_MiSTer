// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "app/doc_read_lane.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "proto/types.h"
#include "ui/doc_text.h"
#include "ui/hd_rows/hd_plan_state.h"
#include "ui/hd_rows/hd_row_plan.h"
#include "ui/hd_rows/state_row.h"
#include "ui/reader_request.h"
#include "ui/types.h"

namespace mister::ui {

struct HdPlanInputs;
struct PageContext;

struct HdReaderState final : public HdPlanState {
    TASTY_SEAT_RESIDENT(Ui);

    explicit HdReaderState(ReaderRequest doc);
    HdReaderState(const HdReaderState&) = delete;
    HdReaderState& operator=(const HdReaderState&) = delete;

    struct Paging {
        proto::FileOffset at{};
        std::vector<proto::FileOffset> back{};
        bool ends = false;
    };

    enum class Showing : std::uint8_t { Loading, Lines, Fault };

    enum class Turn : std::uint8_t { Previous, Next };

    class TurnRow final : public IStateRow<HdReaderState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit TurnRow(Turn turn) noexcept : turn_(turn) {}

        app::hd::PageDescription::Row describe(
            const HdReaderState&,
            const RowView& cx
        ) const override;
        Transition select(HdReaderState&, const RowCx& cx) override;

    private:
        Turn turn_;
    };

    Transition turn_(Turn turn, PageCall& at);
    ReaderRequest doc_;
    DocText::Format format_ = DocText::Format::Plain;
    Paging paging_{};

    proto::FileOffset next_{};
    app::DocReadLane::Ticket out_{};

    bool ask_owed_ = false;
    Showing showing_ = Showing::Loading;
    std::string_view fault_{};

    std::string page_{};
    std::vector<DocText::Line> lines_{};
    infra::Tally refusals_{};
};

class HdReaderPlan final : public HdRowPlan<HdReaderState> {
    TASTY_SEAT_RESIDENT(Ui);

public:
    Footnote row_footnote(RowIndex i, const PageView& at) const override;

    static constexpr RowCount kTurnRows{2};

    static constexpr RowCount kLinesPerPage = menu_mask_rows() - kTurnRows;
    HdReaderPlan(const HdPlanInputs& in, ReaderRequest doc);
    HdReaderPlan(const HdReaderPlan&) = delete;
    HdReaderPlan& operator=(const HdReaderPlan&) = delete;
    PageId id() const override;
    void on_exit(PageCall& at) noexcept override;
    std::string_view title() const override;

    [[nodiscard]] bool remembers_focus() const noexcept override {
        TASTY_SEAT_BODY(HdReaderPlan);
        return false;
    }

    Transition on_tick(PageCall& at) override;

    infra::Tally refusals() const noexcept override {
        TASTY_SEAT_BODY(HdReaderPlan);
        return state_.refusals_;
    }

private:
    using Showing = HdReaderState::Showing;

    class LineRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit LineRow(std::string_view text) noexcept : text_(text) {}

        app::hd::PageDescription::Row describe(const RowView& cx) const override;
        Transition select(const RowCx& cx) override;

    private:
        std::string text_;
    };

    void ask_(proto::FileOffset from, PageCall& at);
    void fail_(std::string_view why);
    void show_(std::string_view bytes, bool ends);
    void build_();
};

}
