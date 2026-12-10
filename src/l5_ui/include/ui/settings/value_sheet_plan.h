// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <functional>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "infra/seat.h"
#include "infra/tally.h"
#include "svc/config/setting_edit.h"
#include "svc/config/setting_id.h"
#include "ui/hd_plan.h"
#include "ui/types.h"
#include "ui/settings/setting_choice.h"
#include "ui/settings/setting_format.h"

namespace mister::ui {

struct HdPlanInputs;

class ValueSheetPlan final : public IHdPlan {
    TASTY_SEAT_RESIDENT(Ui);

public:
    ValueSheetPlan(const HdPlanInputs& in, svc::SettingId id);
    ValueSheetPlan(const ValueSheetPlan&) = delete;
    ValueSheetPlan& operator=(const ValueSheetPlan&) = delete;

    PageId id() const override;
    std::string_view title() const override;
    std::span<const std::reference_wrapper<IRow>> rows() const override;
    Footnote footnote(const IRow& focused) const override;
    std::optional<RowKey> preferred_focus() const noexcept override;
    infra::Tally refusals() const noexcept override;

private:
    class ChoiceRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        ChoiceRow(ValueSheetPlan& plan, RowIndex at) noexcept : plan_(plan), at_(at) {}

        std::optional<RowKey> key() const override;
        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;

    private:
        ValueSheetPlan& plan_;
        RowIndex at_;
    };

    class EndRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        enum class Kind : std::uint8_t { Default, Reset };

        EndRow(ValueSheetPlan& plan, Kind kind, RowKey::Ordinal at) noexcept
            : plan_(plan),
              kind_(kind),
              at_(at) {}

        std::optional<RowKey> key() const override;
        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;

    private:
        ValueSheetPlan& plan_;
        Kind kind_;
        RowKey::Ordinal at_;
    };

    [[nodiscard]] const SettingChoice& choice_(RowIndex at) const;
    [[nodiscard]] bool in_force_(RowIndex at) const;

    Transition apply_(const svc::SettingEdit& edit);

    svc::SettingId id_;
    SettingAccess access_;
    RowSpan<const SettingChoice> choices_;
    infra::Tally refusals_{};
    std::vector<std::unique_ptr<IRow>> owned_;
    std::vector<std::reference_wrapper<IRow>> refs_;
};

}
