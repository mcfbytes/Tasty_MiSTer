// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "app/hd_look.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/hd_rows/hd_plan_state.h"
#include "ui/hd_rows/hd_row_plan.h"
#include "ui/hd_rows/hd_action.h"
#include "ui/hd_rows/hd_ask_row.h"
#include "ui/settings/setting_format.h"
#include "ui/settings/setting_host.h"
#include "svc/types.h"

namespace mister::ui {

class OsdStylePreference;
struct HdPlanInputs;
struct PageContext;

struct HdDisplayState final : public ISettingHost, public HdPlanState {
    TASTY_SEAT_RESIDENT(Ui);

    explicit HdDisplayState(const HdPlanInputs& in);
    HdDisplayState(const HdDisplayState&) = delete;
    HdDisplayState& operator=(const HdDisplayState&) = delete;

    Shown shown(svc::SettingId id, const PageView& at) const override;
    void step(svc::SettingId id, CycleDir dir, PageCall& at) override;
    Transition open(svc::SettingId id, PageCall& at) override;
    using HdPlanState::open;
    void refuse() override;
    void set(svc::SettingId id, const svc::SettingEdit& edit, PageCall& at) override;

    [[nodiscard]] app::HdLook effective_look_(const PageView& at) const;

    void follow_settings_(PageCall& at);

    class HdMenuOffAction final : public IHdActionOf<HdDisplayState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        Transition on_yes(HdDisplayState& s, PageCall& at) override;
    };

    SettingAccess access_;
    infra::Tally refusals_{};
};

class HdDisplayPlan final : public HdRowPlan<HdDisplayState> {
    TASTY_SEAT_RESIDENT(Ui);

public:
    Footnote row_footnote(RowIndex i, const PageView& at) const override;
    explicit HdDisplayPlan(const HdPlanInputs& in);
    HdDisplayPlan(const HdDisplayPlan&) = delete;
    HdDisplayPlan& operator=(const HdDisplayPlan&) = delete;
    PageId id() const override;
    std::string_view title() const override;
    void refresh(PageCall& at) override;
    infra::Tally refusals() const noexcept override;
    std::optional<Transition> answer(const PopupAnswer& answer, PageCall& at) override;
};

}
