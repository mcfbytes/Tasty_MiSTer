// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <optional>

#include "infra/seat.h"
#include "svc/connect/prompt_gen.h"
#include "ui/bt_prompt_rows.h"
#include "ui/connect_slot_plan.h"
#include "ui/pair_start.h"

namespace mister::ui {

struct HdPlanInputs;

class BtPairPlan final : public ConnectSlotPlan {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit BtPairPlan(const HdPlanInputs& in);

    PageId id() const override;
    std::string_view title() const override;
    bool remembers_focus() const noexcept override;
    ConnectDemand connect_demand() const override;
    void on_focus_moved(PageCall& at) override;
    void refresh(PageCall& at) override;
    bool holds_pairing() const override;

    bool slot_shown(SlotId slot, const PageView& at) const override;
    app::hd::PageDescription::Row slot_describe(SlotId slot, const PageView& at) const override;
    Transition slot_select(SlotId slot, PageCall& at) override;
    Transition slot_entered(SlotId slot, const TextEntryResult& result, PageCall& at) override;

private:
    [[nodiscard]] std::optional<BtPromptRows> prompt_(const PageView& at) const;
    bool answer_(svc::connect::PromptAnswer answer, PageCall& at);

    PairStart start_;
    bool show_all_ = false;
    std::optional<svc::connect::PromptGen> entry_gen_{};
    std::optional<svc::connect::PromptGen> shown_gen_{};
};

}
