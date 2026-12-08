// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/hd_plan.h"
#include "ui/settings/setting_format.h"
#include "ui/settings/setting_host.h"
#include "svc/types.h"

namespace mister::ui {

struct HdPlanInputs;

class HdControllersPlan final : public IHdPlan, public ISettingHost {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit HdControllersPlan(const HdPlanInputs& in);
    HdControllersPlan(const HdControllersPlan&) = delete;
    HdControllersPlan& operator=(const HdControllersPlan&) = delete;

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
    SettingAccess access_;
    infra::Tally refusals_{};
    std::string define_label_;

    ISettingHost& host_{*this};
    std::vector<std::unique_ptr<IRow>> owned_;
    std::vector<std::reference_wrapper<IRow>> refs_;
};

}
