// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "app/hd/page_description.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/hd_plan.h"
#include "ui/hd_rows/hd_action.h"
#include "ui/hd_rows/hd_ask_row.h"
#include "ui/page_arg.h"
#include "ui/scripts_entry.h"
#include "ui/settings/setting_format.h"
#include "ui/settings/setting_group.h"
#include "ui/settings/setting_group_row.h"
#include "ui/settings/setting_host.h"
#include "ui/settings/setting_layout.h"
#include "ui/settings/setting_query.h"

namespace mister::ui {

struct HdPlanInputs;
struct PageContext;

[[nodiscard]] SettingQuery settings_query_of(SettingGroup group, SettingTier tier) noexcept;

[[nodiscard]] std::unique_ptr<IRow> settings_row_for(const SettingLayoutRow& row);

class SettingsPlan final : public IHdPlan, public ISettingHost {
    TASTY_SEAT_RESIDENT(Ui);

public:
    SettingsPlan(const HdPlanInputs& in, const SettingQuery& query);
    SettingsPlan(const SettingsPlan&) = delete;
    SettingsPlan& operator=(const SettingsPlan&) = delete;

    PageId id() const override;
    std::string_view title() const override;
    std::span<const std::reference_wrapper<IRow>> rows() const override;
    RowCx row_cx() const override;
    void refresh(const SystemFacts& facts, const SessionFacts& session) override;
    Footnote footnote(const IRow& focused) const override;
    std::optional<RowKey> preferred_focus() const noexcept override;
    infra::Tally refusals() const noexcept override;

    Shown shown(svc::SettingId id) const override;
    void step(svc::SettingId id, CycleDir dir) override;
    Transition open(svc::SettingId id) override;
    void refuse() override;
    void set(svc::SettingId id, const svc::SettingEdit& edit) override;

private:
    class ScriptsVerbRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        ScriptsVerbRow(SettingsPlan& plan, std::string_view label) noexcept
            : plan_(plan),
              label_(label) {}

        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;

    private:
        SettingsPlan& plan_;
        std::string_view label_;
    };

    class RebootAction final : public IHdAction {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit RebootAction(SettingsPlan& plan) noexcept : plan_(plan) {}

        Transition on_yes() override;

    private:
        SettingsPlan& plan_;
    };

    void build_group_(const SettingQuery::ByGroup& q);
    void build_jumps_(bool unwired_only, SettingQuery::ListPage page);
    void add_(std::unique_ptr<IRow> row);
    void add_verb_(const SettingLayoutRow& row);

    SettingQuery query_;
    PageContext& ctx_;
    SettingAccess access_;
    infra::Tally refusals_{};
    ScriptsEntry scripts_entry_;
    RebootAction reboot_action_{*this};

    ISettingHost& host_{*this};
    std::vector<std::unique_ptr<IRow>> owned_;
    std::vector<std::reference_wrapper<IRow>> refs_;
};

}
