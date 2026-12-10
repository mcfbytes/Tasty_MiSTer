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
#include "app/host_vitals.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/hd_plan.h"
#include "ui/hd_rows/hd_notice_key_row.h"
#include "ui/hd_rows/hd_separator_row.h"
#include "ui/page_id.h"
#include "ui/row.h"
#include "ui/settings/setting_format.h"
#include "ui/settings/setting_group.h"
#include "ui/transition.h"
#include "svc/types.h"

namespace mister::ui {

struct HdPlanInputs;
struct PageContext;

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

    Footnote footnote(const IRow& focused) const override;

    void on_focus_moved() override;

    [[nodiscard]] bool rail() const noexcept override;
    infra::Tally refusals() const noexcept override;

    void refresh(const SystemFacts& facts, const SessionFacts& session) override;
    [[nodiscard]] app::StatusDemand status_demand() const override;

private:
    using State = decltype(app::hd::PageDescription::Row::value);

    struct States {
        State picture{};
        State network{};
        State storage{};
        State changed{};
        friend bool operator==(const States&, const States&) = default;
    };

    [[nodiscard]] std::string_view state_of_(SettingGroup group) const;
    [[nodiscard]] States read_states_() const;
    void build_();

    PageContext& ctx_;
    SettingAccess access_;
    infra::Tally refusals_{};
    States states_{};
    std::vector<std::unique_ptr<IRow>> owned_;

    std::vector<HdNoticeKeyRow> keyed_;
    std::vector<std::reference_wrapper<IRow>> refs_;
};

}
