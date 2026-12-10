// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <functional>
#include <optional>
#include <span>
#include <string_view>

#include "infra/seat.h"
#include "infra/tally.h"
#include "svc/alt_ini_index.h"
#include "svc/ini_catalog.h"
#include "ui/confirm_body.h"
#include "ui/confirm_host.h"
#include "ui/hd_plan.h"

namespace mister::ui {

struct HdPlanInputs;
struct PageContext;

class HdSettingsProfilePlan final : public IHdPlan, private IConfirmHost {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit HdSettingsProfilePlan(const HdPlanInputs& in);
    HdSettingsProfilePlan(const HdSettingsProfilePlan&) = delete;
    HdSettingsProfilePlan& operator=(const HdSettingsProfilePlan&) = delete;

    PageId id() const override;
    std::string_view title() const override;
    std::span<const std::reference_wrapper<IRow>> rows() const override;
    Footnote footnote(const IRow& focused) const override;
    std::optional<RowKey> preferred_focus() const noexcept override;
    void refresh(const SystemFacts& facts, const SessionFacts& session) override;
    infra::Tally refusals() const noexcept override;

private:
    class ProfileRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        ProfileRow(HdSettingsProfilePlan& plan, svc::IniChoice choice) noexcept
            : plan_(plan),
              choice_(choice) {}

        std::optional<RowKey> key() const override;
        bool shown() const override;
        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;

    private:
        HdSettingsProfilePlan& plan_;
        svc::IniChoice choice_;
    };

    Transition ask_(svc::IniChoice choice);
    Transition on_confirm(RowIndex choice) override;

    void read_catalog_();

    [[nodiscard]] bool offers_(svc::IniChoice choice) const noexcept;
    [[nodiscard]] std::string_view name_of_(svc::IniChoice choice) const noexcept;

    PageContext& ctx_;
    svc::IniCatalog catalog_{};
    std::optional<svc::IniChoice> asked_{};
    ConfirmBody body_{};
    ProfileRow main_{*this, svc::IniChoice::Main};
    ProfileRow alt1_{*this, svc::IniChoice::Alt1};
    ProfileRow alt2_{*this, svc::IniChoice::Alt2};
    ProfileRow alt3_{*this, svc::IniChoice::Alt3};
    std::array<std::reference_wrapper<IRow>, 4> rows_{main_, alt1_, alt2_, alt3_};
    infra::Tally refusals_{};
};

}
