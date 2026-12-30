// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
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

class HdAdvancedListPlan final : public HdEnginePlan {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit HdAdvancedListPlan(const HdPlanInputs& in);

    PageId id() const override {
        TASTY_SEAT_BODY(HdAdvancedListPlan);
        return PageId::AdvancedMapList;
    }

    void refresh(PageCall& at) override;

    static constexpr RowIndex kCountRow{};
    static constexpr RowIndex kFirstRule = kCountRow.next();
    static constexpr RowCount kRules = RowCount::truncating(svc::AdvancedSlot::kCount);
    static constexpr RowIndex kNewRow = kFirstRule + kRules;
    static constexpr RowIndex kClearRow = kNewRow.next();

    [[nodiscard]] static std::string label_of(
        const AdvancedDoc& doc,
        svc::AdvancedSlot slot,
        std::span<const JoyMapPrompt> buttons
    );

protected:
    bool row_shown(RowIndex row, const PageView& at) const override;
    app::hd::PageDescription::Row row_describe(RowIndex row, const PageView& at) const override;
    Transition row_select(RowIndex row, PageCall& at) override;
    std::string_view row_help(RowIndex at) const override;

private:
    void reload_(PageCall& at);

    [[nodiscard]] static std::optional<svc::AdvancedSlot> rule_at_(RowIndex at) noexcept;

    svc::KeyHash device_{};
    EngineCore core_;
    std::vector<JoyMapPrompt> buttons_;
    std::optional<app::input::RosterEntry> entry_{};
    std::optional<AdvancedDoc> doc_{};
    infra::Tally seen_writes_{};
};

}
