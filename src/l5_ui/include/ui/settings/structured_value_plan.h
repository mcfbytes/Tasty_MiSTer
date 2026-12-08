// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <functional>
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
#include "ui/hd_plan.h"
#include "ui/settings/setting_format.h"
#include "ui/settings/setting_host.h"
#include "ui/settings/settings_port.h"
#include "ui/settings/structured_form.h"

namespace mister::ui {

struct HdPlanInputs;

class StructuredValuePlan final : public IHdPlan, public ISettingHost {
    TASTY_SEAT_RESIDENT(Ui);

public:
    StructuredValuePlan(const HdPlanInputs& in, svc::SettingId id);
    StructuredValuePlan(const StructuredValuePlan&) = delete;
    StructuredValuePlan& operator=(const StructuredValuePlan&) = delete;

    PageId id() const override;
    std::string_view title() const override;
    std::span<const std::reference_wrapper<IRow>> rows() const override;
    RowCx row_cx() const override;
    Footnote footnote(const IRow& focused) const override;
    infra::Tally refusals() const noexcept override;

    Shown shown(svc::SettingId id) const override;
    void step(svc::SettingId id, CycleDir dir) override;
    Transition open(svc::SettingId id) override;
    void refuse() override;
    void set(svc::SettingId id, const svc::SettingEdit& edit) override;

private:
    using EntryIndex = svc::SettingEdit::EntryIndex;

    class FieldRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        FieldRow(StructuredValuePlan& plan, RowIndex at) noexcept : plan_(plan), at_(at) {}

        bool shown() const override;
        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;
        Transition step(CycleDir dir, const RowCx&) override;

    private:
        StructuredValuePlan& plan_;
        RowIndex at_;
    };

    class EntryRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        EntryRow(StructuredValuePlan& plan, EntryIndex at) noexcept : plan_(plan), at_(at) {}

        bool shown() const override;
        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;

    private:
        StructuredValuePlan& plan_;
        EntryIndex at_;
    };

    class ActionRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit ActionRow(StructuredValuePlan& plan) noexcept : plan_(plan) {}

        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;

    private:
        StructuredValuePlan& plan_;
    };

    [[nodiscard]] bool editable_() const;
    [[nodiscard]] bool listing_() const noexcept;

    [[nodiscard]] bool has_entry_(EntryIndex at) const;
    void step_field_(RowIndex at, CycleDir dir);
    Transition save_();
    Transition add_entry_();
    Transition remove_entry_(EntryIndex at);

    [[nodiscard]] bool list_busy_();
    void list_sent_();

    struct ListSent {
        svc::IniStamp stamp{};
        SettingsPort::Time until{};
    };

    svc::SettingId id_;
    SettingAccess access_;
    std::unique_ptr<IStructuredForm> form_;
    infra::Tally refusals_{};
    std::optional<ListSent> sent_{};
    std::vector<std::unique_ptr<IRow>> owned_;
    std::vector<std::reference_wrapper<IRow>> refs_;
};

}
