// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "app/hd/hd_osd_ask.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/hd_plan.h"
#include "ui/settings/front_end_bg_door.h"
#include "ui/types.h"

namespace mister::ui {

struct HdPlanInputs;

class FrontEndBgSheetPlan final : public IHdPlan {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit FrontEndBgSheetPlan(const HdPlanInputs& in);
    FrontEndBgSheetPlan(const FrontEndBgSheetPlan&) = delete;
    FrontEndBgSheetPlan& operator=(const FrontEndBgSheetPlan&) = delete;

    PageId id() const override;
    std::string_view title() const override;
    std::span<const std::reference_wrapper<IRow>> rows() const override;
    Footnote footnote(const IRow& focused) const override;
    std::optional<RowKey> preferred_focus() const noexcept override;
    infra::Tally refusals() const noexcept override;

private:
    class ModeRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        ModeRow(FrontEndBgSheetPlan& plan, app::hd::FrontEndBg mode) noexcept
            : plan_(plan),
              mode_(mode) {}

        std::optional<RowKey> key() const override;
        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;

    private:
        FrontEndBgSheetPlan& plan_;
        app::hd::FrontEndBg mode_;
    };

    [[nodiscard]] static RowKey key_of_(app::hd::FrontEndBg mode) noexcept;
    [[nodiscard]] bool offered_() const noexcept;

    FrontEndBgDoor door_;
    infra::Tally refusals_{};
    std::vector<std::unique_ptr<IRow>> owned_;
    std::vector<std::reference_wrapper<IRow>> refs_;
};

}
