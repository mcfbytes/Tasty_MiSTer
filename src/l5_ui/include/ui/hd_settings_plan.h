// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "app/hd/page_description.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/hd_plan.h"
#include "ui/hd_rows/hd_separator_row.h"
#include "ui/page_id.h"
#include "ui/row.h"
#include "ui/settings/setting_format.h"
#include "ui/settings/setting_group.h"
#include "ui/transition.h"
#include "svc/types.h"

namespace mister::ui {

struct HdPlanInputs;

class HdSettingsPlan final : public IHdPlan {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit HdSettingsPlan(const HdPlanInputs& in);
    HdSettingsPlan(const HdSettingsPlan&) = delete;
    HdSettingsPlan& operator=(const HdSettingsPlan&) = delete;

    PageId id() const override;

    PageFacts facts() const override;
    std::string_view title() const override;
    std::span<const std::reference_wrapper<IRow>> rows() const override;
    RowCount pinned() const noexcept override;
    infra::Tally refusals() const noexcept override;

private:
    class HdEnterClassicRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit HdEnterClassicRow(PageId classic) noexcept : classic_(classic) {}

        std::optional<RowKey> key() const override;
        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;

    private:
        PageId classic_;
    };

    [[nodiscard]] std::string_view state_of_(SettingGroup group);

    SettingAccess access_;
    infra::Tally refusals_{};
    SettingValueLabel state_{};
    HdSeparatorRow separator_;
    HdEnterClassicRow advanced_;
    std::vector<std::unique_ptr<IRow>> owned_;
    std::vector<std::reference_wrapper<IRow>> refs_;
};

}
