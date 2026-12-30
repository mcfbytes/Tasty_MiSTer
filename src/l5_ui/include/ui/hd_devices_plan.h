// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "app/hd/icon_id.h"
#include "app/input/device_roster.h"
#include "infra/opt_ref.h"
#include "infra/percent.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "svc/config/setting_id.h"
#include "svc/types.h"
#include "ui/hd_rows/hd_row_plan.h"
#include "ui/hd_rows/hd_value_row.h"
#include "ui/settings/setting_format.h"
#include "ui/settings/setting_host.h"

namespace mister::ui {

struct HdPlanInputs;
struct PageContext;

struct HdDevicesState final : public ISettingHost {
    TASTY_SEAT_RESIDENT(Ui);

    explicit HdDevicesState(const HdPlanInputs& in);
    HdDevicesState(const HdDevicesState&) = delete;
    HdDevicesState& operator=(const HdDevicesState&) = delete;

    Shown shown(svc::SettingId id, const PageView& at) const override;
    void step(svc::SettingId id, CycleDir dir, PageCall& at) override;
    Transition open(svc::SettingId id, PageCall& at) override;
    void refuse() override;
    void set(svc::SettingId id, const svc::SettingEdit& edit, PageCall& at) override;
    void settle_(PageCall& at) noexcept;
    SettingAccess access_;
    infra::Tally refusals_{};
    bool absent_ = true;
    bool none_ = false;
    enum class Gate : std::uint8_t { Absent, NoneFound };

    [[nodiscard]] bool open(Gate gate) const noexcept {
        TASTY_SEAT_BODY(HdDevicesState);
        return gate == Gate::Absent ? absent_ : none_;
    }
};

class HdDevicesPlan final : public HdRowPlan<HdDevicesState> {
    TASTY_SEAT_RESIDENT(Ui);

public:
    Footnote row_footnote(RowIndex i, const PageView& at) const override;
    explicit HdDevicesPlan(const HdPlanInputs& in);
    HdDevicesPlan(const HdDevicesPlan&) = delete;
    HdDevicesPlan& operator=(const HdDevicesPlan&) = delete;
    PageId id() const override;
    std::string_view title() const override;
    infra::Tally refusals() const noexcept override;
    std::optional<Transition> answer(const PopupAnswer& answer, PageCall& at) override;

    void refresh(PageCall& at) override;

    ConnectDemand connect_demand() const override;

private:
    class DeviceRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit DeviceRow(RowIndex at) noexcept : at_(at) {}

        bool shown(const RowView& cx) const override;
        app::hd::PageDescription::Row describe(const RowView& cx) const override;
        Transition select(const RowCx& cx) override;

    private:
        [[nodiscard]] infra::OptRef<const app::input::RosterEntry> entry_(
            const PageView& at
        ) const noexcept;
        RowIndex at_;
    };
};

}
