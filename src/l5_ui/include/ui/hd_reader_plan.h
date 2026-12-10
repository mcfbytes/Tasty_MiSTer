// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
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
#include "ui/hd_plan.h"
#include "ui/reader_request.h"
#include "ui/types.h"

namespace mister::ui {

struct HdPlanInputs;
struct PageContext;

class HdReaderPlan final : public IHdPlan {
    TASTY_SEAT_RESIDENT(Ui);

public:
    static constexpr RowCount kTurnRows{2};

    static constexpr RowCount kLinesPerPage = menu_mask_rows() - kTurnRows;

    HdReaderPlan(const HdPlanInputs& in, ReaderRequest doc);
    HdReaderPlan(const HdReaderPlan&) = delete;
    HdReaderPlan& operator=(const HdReaderPlan&) = delete;

    ~HdReaderPlan() override;

    PageId id() const override;
    std::string_view title() const override;
    std::span<const std::reference_wrapper<IRow>> rows() const override;

    Footnote footnote(const IRow& focused) const override;

    [[nodiscard]] bool remembers_focus() const noexcept override {
        TASTY_SEAT_BODY(HdReaderPlan);
        return false;
    }

    Transition on_tick() override;

    infra::Tally refusals() const noexcept override {
        TASTY_SEAT_BODY(HdReaderPlan);
        return refusals_;
    }

private:
    struct Paging {
        proto::FileOffset at{};
        std::vector<proto::FileOffset> back{};
        bool ends = false;
    };

    enum class Showing : std::uint8_t { Loading, Lines, Fault };

    enum class Turn : std::uint8_t { Previous, Next };

    class LineRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit LineRow(std::string_view text) noexcept : text_(text) {}

        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;

    private:
        std::string_view text_;
    };

    class TurnRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        TurnRow(HdReaderPlan& plan, Turn turn) noexcept : plan_(plan), turn_(turn) {}

        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;

    private:
        HdReaderPlan& plan_;
        Turn turn_;
    };

    void ask_(proto::FileOffset from);
    void fail_(std::string_view why);
    void show_(std::string_view bytes, bool ends);
    void build_();
    Transition turn_(Turn turn);

    PageContext& ctx_;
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
    std::vector<std::unique_ptr<IRow>> rows_;
    std::vector<std::reference_wrapper<IRow>> refs_;
};

}
