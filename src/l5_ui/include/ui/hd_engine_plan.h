// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

#include "app/hd/page_description.h"
#include "app/input/device_roster.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "svc/types.h"
#include "ui/hd_plan.h"
#include "app/map_sources.h"
#include "ui/row.h"
#include "ui/types.h"

namespace mister::ui {

struct PageContext;

class HdEnginePlan : public IHdPlan {
    TASTY_SEAT_RESIDENT(Ui);

public:
    std::string_view title() const override {
        TASTY_SEAT_BODY(HdEnginePlan);
        return title_;
    }

    [[nodiscard]] RowCount row_count() const override {
        TASTY_SEAT_BODY(HdEnginePlan);
        return count_;
    }

    [[nodiscard]] Footnote row_footnote(RowIndex row, const PageView& at) const override;

    infra::Tally refusals() const noexcept override {
        TASTY_SEAT_BODY(HdEnginePlan);
        return refusals_;
    }

    [[nodiscard]] bool row_shown(RowIndex row, const PageView&) const override {
        TASTY_SEAT_BODY(HdEnginePlan);
        return count_.contains(row);
    }

    [[nodiscard]] app::hd::PageDescription::Row row_describe(
        RowIndex row,
        const PageView& at
    ) const override = 0;
    Transition row_select(RowIndex row, PageCall& at) override = 0;

    Transition row_step(RowIndex row, CycleDir dir, PageCall&) override {
        TASTY_SEAT_BODY(HdEnginePlan);
        (void)row;
        (void)dir;
        return Transition{};
    }

protected:
    explicit HdEnginePlan(std::string title) : title_(std::move(title)) {}

    HdEnginePlan(const HdEnginePlan&) = delete;
    HdEnginePlan& operator=(const HdEnginePlan&) = delete;

    void make_rows_(RowCount count) noexcept {
        TASTY_SEAT_BODY(HdEnginePlan);
        count_ = count;
    }

    [[nodiscard]] virtual std::string_view row_help(RowIndex at) const {
        (void)at;
        return {};
    }

    [[nodiscard]] infra::OptRef<const app::input::RosterEntry> entry_of_(
        svc::KeyHash key,
        const PageView& at
    ) const;

    [[nodiscard]] app::MapSources sources_(const PageView& at) const;

    [[nodiscard]] infra::Tally writes_seen_(const PageView& at) const;

    void refuse_() noexcept { refusals_.add(); }

private:
    std::string title_;
    infra::Tally refusals_{};
    RowCount count_{};
};

}
