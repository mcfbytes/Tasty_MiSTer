// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <functional>
#include <memory>
#include <span>
#include <string_view>
#include <vector>

#include "infra/seat.h"
#include "infra/tally.h"
#include "svc/types.h"
#include "ui/hd_plan.h"
#include "ui/hd_rows/hd_action.h"
#include "ui/hd_rows/hd_gated_row.h"
#include "ui/hd_rows/hd_value_row.h"
#include "ui/settings/setting_format.h"
#include "ui/settings/setting_host.h"

namespace mister::ui {

struct HdPlanInputs;
struct PageContext;

class HdPlayersPlan final : public IHdPlan, public ISettingHost {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit HdPlayersPlan(const HdPlanInputs& in);
    HdPlayersPlan(const HdPlayersPlan&) = delete;
    HdPlayersPlan& operator=(const HdPlayersPlan&) = delete;

    PageId id() const override;
    std::string_view title() const override;
    std::span<const std::reference_wrapper<IRow>> rows() const override;
    RowCx row_cx() const override;
    Footnote footnote(const IRow& focused) const override;
    infra::Tally refusals() const noexcept override;

    void refresh(const SystemFacts& facts, const SessionFacts& session) override;

    Shown shown(svc::SettingId id) const override;
    void step(svc::SettingId id, CycleDir dir) override;
    Transition open(svc::SettingId id) override;
    void refuse() override;
    void set(svc::SettingId id, const svc::SettingEdit& edit) override;

private:
    class HolderRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        HolderRow(const HdPlayersPlan& plan, svc::PlayerIndex player) noexcept
            : plan_(plan),
              player_(player) {}

        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;

    private:
        const HdPlayersPlan& plan_;
        svc::PlayerIndex player_;
    };

    class ResetAction final : public IHdAction {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit ResetAction(HdPlayersPlan& plan) noexcept : plan_(plan) {}

        Transition on_yes() override;

    private:
        HdPlayersPlan& plan_;
    };

    PageContext& ctx_;
    SettingAccess access_;
    infra::Tally refusals_{};
    ISettingHost& host_{*this};
    bool absent_ = true;
    HdValueRow absent_row_{HdValueRow::Spec{.label = "Not available", .value = {}}};
    HdGatedRow absent_gate_{absent_row_, absent_};
    ResetAction reset_action_{*this};
    std::vector<std::unique_ptr<IRow>> owned_;
    std::vector<std::reference_wrapper<IRow>> refs_;
};

}
