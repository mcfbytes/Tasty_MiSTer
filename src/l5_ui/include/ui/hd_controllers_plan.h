// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/hd_rows/hd_plan_state.h"
#include "ui/hd_rows/hd_row_plan.h"
#include "ui/settings/setting_format.h"
#include "ui/settings/setting_host.h"
#include "svc/types.h"

namespace mister::ui {

struct HdPlanInputs;

struct HdControllersState final : public ISettingHost, public HdPlanState {
    TASTY_SEAT_RESIDENT(Ui);

    explicit HdControllersState(const HdPlanInputs& in);
    HdControllersState(const HdControllersState&) = delete;
    HdControllersState& operator=(const HdControllersState&) = delete;

    Shown shown(svc::SettingId id, const PageView& at) const override;
    void step(svc::SettingId id, CycleDir dir, PageCall& at) override;
    Transition open(svc::SettingId id, PageCall& at) override;
    using HdPlanState::open;
    void refuse() override;
    void set(svc::SettingId id, const svc::SettingEdit& edit, PageCall& at) override;
    SettingAccess access_;
    infra::Tally refusals_{};
    std::string define_label_;
};

class HdControllersPlan final : public HdRowPlan<HdControllersState> {
    TASTY_SEAT_RESIDENT(Ui);

public:
    Footnote row_footnote(RowIndex i, const PageView& at) const override;
    explicit HdControllersPlan(const HdPlanInputs& in);
    HdControllersPlan(const HdControllersPlan&) = delete;
    HdControllersPlan& operator=(const HdControllersPlan&) = delete;
    PageId id() const override;
    std::string_view title() const override;
    infra::Tally refusals() const noexcept override;
    std::optional<Transition> answer(const PopupAnswer& answer, PageCall& at) override;
};

}
