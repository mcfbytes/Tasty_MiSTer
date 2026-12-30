// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <string_view>

#include "infra/seat.h"
#include "infra/tally.h"
#include "svc/alt_ini_index.h"
#include "svc/ini_catalog.h"
#include "ui/confirm_host.h"
#include "ui/hd_rows/hd_plan_state.h"
#include "ui/hd_rows/hd_row_plan.h"
#include "ui/hd_rows/state_row.h"
#include "ui/types.h"

namespace mister::ui {

struct HdPlanInputs;
struct PageContext;

struct HdSettingsProfileState final : public HdPlanState {
    TASTY_SEAT_RESIDENT(Ui);

    HdSettingsProfileState() = default;
    HdSettingsProfileState(const HdSettingsProfileState&) = delete;
    HdSettingsProfileState& operator=(const HdSettingsProfileState&) = delete;

    class ProfileRow final : public IStateRow<HdSettingsProfileState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit ProfileRow(svc::IniChoice choice) noexcept : choice_(choice) {}

        std::optional<RowKey> key() const override;
        bool shown(const HdSettingsProfileState& s, const RowView& cx) const override;
        app::hd::PageDescription::Row describe(
            const HdSettingsProfileState& s,
            const RowView& cx
        ) const override;
        Transition select(HdSettingsProfileState& s, const RowCx& cx) override;

    private:
        svc::IniChoice choice_;
    };

    class MoreRow final : public IStateRow<HdSettingsProfileState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        app::hd::PageDescription::Row describe(
            const HdSettingsProfileState& s,
            const RowView& cx
        ) const override;
        Transition select(HdSettingsProfileState& s, const RowCx& cx) override;
    };

    Transition ask_(svc::IniChoice choice, PageCall& at);

    void read_catalog_(PageCall& at);

    [[nodiscard]] bool offers_(svc::IniChoice choice) const noexcept;
    [[nodiscard]] std::string_view name_of_(svc::IniChoice choice) const noexcept;
    svc::IniCatalog catalog_{};
    std::optional<svc::IniChoice> asked_{};
    AskId ticket_{};
    infra::Tally refusals_{};
    bool second_ = false;
    bool relist_ = false;
};

class HdSettingsProfilePlan final : public HdRowPlan<HdSettingsProfileState>, private IConfirmHost {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit HdSettingsProfilePlan(const HdPlanInputs& in);
    HdSettingsProfilePlan(const HdSettingsProfilePlan&) = delete;
    HdSettingsProfilePlan& operator=(const HdSettingsProfilePlan&) = delete;

    PageId id() const override;
    std::string_view title() const override;
    Footnote row_footnote(RowIndex i, const PageView& at) const override;
    std::optional<RowKey> preferred_focus(const PageView& at) const noexcept override;
    void refresh(PageCall& at) override;
    std::optional<Transition> answer(const PopupAnswer& answer, PageCall& at) override;
    infra::Tally refusals() const noexcept override;

private:
    static constexpr RowCount kPerPage = menu_mask_rows() - kOneRow;
    static_assert(
        RowCount{svc::kMaxAltInis + 1} <= kPerPage + kPerPage,
        "two pages hold every slot"
    );

    Transition on_confirm(RowIndex choice, PageCall& at) override;

    void lay_();
    void after_row(PageCall& at) override;
};

}
