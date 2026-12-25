// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <functional>
#include <span>
#include <string_view>

#include "infra/seat.h"
#include "infra/tally.h"
#include "proto/types.h"
#include "ui/hd_plan.h"
#include "ui/hd_rewalk.h"
#include "ui/row.h"
#include "ui/hd_table_options_plan.h"

namespace mister::ui {

struct HdPlanInputs;

class HdMt32PiPlan final : public IHdPlan, public IHdRewalk {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit HdMt32PiPlan(const HdPlanInputs& in);
    HdMt32PiPlan(const HdMt32PiPlan&) = delete;
    HdMt32PiPlan& operator=(const HdMt32PiPlan&) = delete;

    PageId id() const override;
    std::string_view title() const override;
    std::span<const std::reference_wrapper<IRow>> rows() const override;
    infra::Tally refusals() const noexcept override;
    infra::OptRef<IHdRewalk> rewalker() override;

    void rewalk(const proto::ItemTable& table, const BuildEnv& env) override;

private:
    class CurrentRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit CurrentRow(proto::OsdMask mask) noexcept : mask_(mask) {}

        void reports(proto::OsdMask mask) noexcept;
        app::hd::PageDescription::Row describe(const RowCx&) const override;

        Transition select(const RowCx&) override;

    private:
        proto::OsdMask mask_;
    };

    CurrentRow current_;
    HdTableRows table_;
};

}
