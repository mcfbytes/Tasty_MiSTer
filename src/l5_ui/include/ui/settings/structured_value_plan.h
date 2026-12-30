// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "app/hd/page_description.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "svc/config/ini_stamp.h"
#include "svc/config/setting_edit.h"
#include "svc/config/setting_id.h"
#include "ui/hd_rows/hd_plan_state.h"
#include "ui/hd_rows/hd_row_plan.h"
#include "ui/hd_rows/state_row.h"
#include "ui/settings/setting_format.h"
#include "ui/settings/setting_host.h"
#include "ui/settings/settings_port.h"
#include "ui/settings/structured_form.h"

namespace mister::ui {

struct HdPlanInputs;

struct StructuredValueState final : public ISettingHost, public HdPlanState {
    TASTY_SEAT_RESIDENT(Ui);

    StructuredValueState(const HdPlanInputs& in, svc::SettingId id);
    StructuredValueState(const StructuredValueState&) = delete;
    StructuredValueState& operator=(const StructuredValueState&) = delete;

    Shown shown(svc::SettingId id, const PageView& at) const override;
    void step(svc::SettingId id, CycleDir dir, PageCall& at) override;
    Transition open(svc::SettingId id, PageCall& at) override;
    using HdPlanState::open;
    void refuse() override;
    void set(svc::SettingId id, const svc::SettingEdit& edit, PageCall& at) override;
    using EntryIndex = svc::SettingEdit::EntryIndex;

    class FieldRow final : public IStateRow<StructuredValueState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit FieldRow(RowIndex at) noexcept : at_(at) {}

        bool shown(const StructuredValueState&, const RowView& cx) const override;
        app::hd::PageDescription::Row describe(
            const StructuredValueState&,
            const RowView& cx
        ) const override;
        Transition select(StructuredValueState&, const RowCx& cx) override;
        Transition step(StructuredValueState&, CycleDir dir, const RowCx& cx) override;

    private:
        RowIndex at_;
    };

    class EntryRow final : public IStateRow<StructuredValueState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit EntryRow(EntryIndex at) noexcept : at_(at) {}

        bool shown(const StructuredValueState&, const RowView& cx) const override;
        app::hd::PageDescription::Row describe(
            const StructuredValueState&,
            const RowView& cx
        ) const override;
        Transition select(StructuredValueState&, const RowCx& cx) override;

    private:
        EntryIndex at_;
    };

    class ActionRow final : public IStateRow<StructuredValueState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        app::hd::PageDescription::Row describe(
            const StructuredValueState&,
            const RowView& cx
        ) const override;
        Transition select(StructuredValueState&, const RowCx& cx) override;
    };

    [[nodiscard]] bool editable_(const PageView& at) const;
    [[nodiscard]] bool listing_() const noexcept;

    [[nodiscard]] bool has_entry_(EntryIndex pos, const PageView& at) const;
    void step_field_(RowIndex row, CycleDir dir, PageCall& at);
    Transition save_(PageCall& at);
    Transition add_entry_(PageCall& at);
    Transition remove_entry_(EntryIndex pos, PageCall& at);

    [[nodiscard]] bool list_busy_(PageCall& at);
    void list_sent_(PageCall& at);

    struct ListSent {
        svc::IniStamp stamp{};
        SettingsPort::Time until{};
    };

    svc::SettingId id_;
    SettingAccess access_;
    std::unique_ptr<IStructuredForm> form_;
    infra::Tally refusals_{};
    std::optional<ListSent> sent_{};
};

class StructuredValuePlan final : public HdRowPlan<StructuredValueState> {
    TASTY_SEAT_RESIDENT(Ui);

public:
    Footnote row_footnote(RowIndex i, const PageView& at) const override;
    StructuredValuePlan(const HdPlanInputs& in, svc::SettingId id);
    StructuredValuePlan(const StructuredValuePlan&) = delete;
    StructuredValuePlan& operator=(const StructuredValuePlan&) = delete;
    PageId id() const override;
    std::string_view title() const override;
    infra::Tally refusals() const noexcept override;
    std::optional<Transition> answer(const PopupAnswer& answer, PageCall& at) override;
};

}
