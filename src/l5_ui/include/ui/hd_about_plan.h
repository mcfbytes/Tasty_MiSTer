// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "app/host_vitals.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/hd_plan.h"
#include "ui/hd_rows/hd_value_row.h"
#include "ui/scripts_entry.h"
#include "ui/system_facts.h"

namespace mister::ui {

struct HdPlanInputs;
struct PageContext;

class HdAboutPlan final : public IHdPlan {
    TASTY_SEAT_RESIDENT(Ui);

public:
    struct Credit {
        std::string_view label;
        std::string_view value;
    };

    explicit HdAboutPlan(const HdPlanInputs& in);
    HdAboutPlan(const HdAboutPlan&) = delete;
    HdAboutPlan& operator=(const HdAboutPlan&) = delete;

    PageId id() const override;
    std::string_view title() const override;
    std::span<const std::reference_wrapper<IRow>> rows() const override;

    void refresh(const SystemFacts& facts, const SessionFacts& session) override;
    Footnote footnote(const IRow& focused) const override;
    infra::Tally refusals() const noexcept override;

    [[nodiscard]] app::StatusDemand status_demand() const override;

private:
    struct AboutFacts {
        std::string version;
        std::string os_version;
        std::string kernel;
        std::string real_time;
        std::string storage;
        friend bool operator==(const AboutFacts&, const AboutFacts&) = default;
    };

    class LicenceRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        LicenceRow(HdAboutPlan& plan, Credit credit) noexcept : plan_(plan), credit_(credit) {}

        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;

    private:
        HdAboutPlan& plan_;
        Credit credit_;
    };

    class SoftwareRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit SoftwareRow(HdAboutPlan& plan) noexcept : plan_(plan) {}

        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;

    private:
        HdAboutPlan& plan_;
    };

    [[nodiscard]] AboutFacts about_of(const SystemFacts& facts) const;
    void build_();

    Transition open_licences_();

    PageContext& ctx_;
    ScriptsEntry scripts_entry_;
    AboutFacts shown_{};
    infra::OptRef<const IRow> software_{};
    std::vector<const IRow*> credits_;
    infra::Tally refusals_{};
    std::vector<std::unique_ptr<IRow>> rows_;
    std::vector<std::reference_wrapper<IRow>> refs_;
};

}
