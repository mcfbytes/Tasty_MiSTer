// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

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

    std::span<const std::reference_wrapper<IRow>> rows() const override {
        TASTY_SEAT_BODY(HdEnginePlan);
        return refs_;
    }

    Footnote footnote(const IRow& focused) const override;

    infra::Tally refusals() const noexcept override {
        TASTY_SEAT_BODY(HdEnginePlan);
        return refusals_;
    }

protected:
    HdEnginePlan(PageContext& ctx, std::string title) : ctx_(ctx), title_(std::move(title)) {}

    HdEnginePlan(const HdEnginePlan&) = delete;
    HdEnginePlan& operator=(const HdEnginePlan&) = delete;

    void make_rows_(RowCount count);

    [[nodiscard]] virtual bool row_shown(RowIndex at) const {
        (void)at;
        return true;
    }

    [[nodiscard]] virtual app::hd::PageDescription::Row row_describe(RowIndex at) const = 0;
    virtual Transition row_select(RowIndex at) = 0;

    virtual Transition row_step(RowIndex at, CycleDir dir) {
        (void)at;
        (void)dir;
        return Transition{};
    }

    [[nodiscard]] virtual std::string_view row_help(RowIndex at) const {
        (void)at;
        return {};
    }

    [[nodiscard]] infra::OptRef<const app::input::RosterEntry> entry_of_(svc::KeyHash key) const;

    [[nodiscard]] app::MapSources sources_() const;

    [[nodiscard]] infra::Tally writes_seen_() const;

    void refuse_() noexcept { refusals_.add(); }

    PageContext& ctx_;

private:
    class EngineRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        EngineRow(HdEnginePlan& host, RowIndex at) noexcept : host_(host), at_(at) {}

        bool shown() const override;
        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;
        Transition step(CycleDir dir, const RowCx&) override;

    private:
        HdEnginePlan& host_;
        RowIndex at_;
    };

    std::string title_;
    infra::Tally refusals_{};
    std::vector<std::unique_ptr<IRow>> owned_;
    std::vector<std::reference_wrapper<IRow>> refs_;
};

}
