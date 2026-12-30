// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "app/input/device_roster.h"
#include "infra/seat.h"
#include "svc/types.h"
#include "ui/advanced_doc.h"
#include "ui/engine_core.h"
#include "ui/hd_engine_plan.h"
#include "ui/joymap_prompt.h"

namespace mister::ui {

struct HdPlanInputs;

class HdAdvancedButtonsPlan final : public HdEnginePlan {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit HdAdvancedButtonsPlan(const HdPlanInputs& in);

    PageId id() const override {
        TASTY_SEAT_BODY(HdAdvancedButtonsPlan);
        return PageId::AdvancedMapButtons;
    }

    void refresh(PageCall& at) override;

protected:
    bool row_shown(RowIndex row, const PageView& at) const override;
    app::hd::PageDescription::Row row_describe(RowIndex row, const PageView& at) const override;
    Transition row_select(RowIndex row, PageCall& at) override;
    Transition row_step(RowIndex row, CycleDir dir, PageCall& at) override;
    std::string_view row_help(RowIndex at) const override;

private:
    void reload_(PageCall& at);

    [[nodiscard]] infra::OptRef<const JoyMapPrompt> prompt_(RowIndex at) const noexcept;
    [[nodiscard]] bool pressed_(RowIndex at) const;

    std::optional<app::input::RosterEntry> entry_{};
    std::optional<AdvancedDoc> doc_{};
    EngineCore core_;
    std::vector<JoyMapPrompt> buttons_;
    svc::KeyHash device_{};
    svc::AdvancedSlot slot_{};
    infra::Tally seen_writes_{};
};

}
