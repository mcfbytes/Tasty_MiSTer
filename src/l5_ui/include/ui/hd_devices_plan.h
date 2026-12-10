// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <functional>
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
#include "ui/hd_plan.h"
#include "ui/hd_rows/hd_gated_row.h"
#include "ui/hd_rows/hd_value_row.h"
#include "ui/settings/setting_format.h"
#include "ui/settings/setting_host.h"

namespace mister::ui {

struct HdPlanInputs;
struct PageContext;
class PrivacyMask;

[[nodiscard]] const app::input::DeviceRoster* controller_roster(const PageContext& ctx) noexcept;
[[nodiscard]] app::hd::IconId device_kind_icon(app::input::DeviceKind kind) noexcept;
[[nodiscard]] app::hd::IconId device_bus_icon(app::input::DeviceBus bus) noexcept;
[[nodiscard]] std::string_view device_kind_word(app::input::DeviceKind kind) noexcept;
[[nodiscard]] std::string_view device_bus_word(app::input::DeviceBus bus) noexcept;

[[nodiscard]] std::optional<infra::Percent> device_battery(
    const PageContext& ctx,
    const app::input::RosterEntry& entry
);

[[nodiscard]] app::hd::IconId battery_icon(std::optional<infra::Percent> level) noexcept;

[[nodiscard]] std::string device_name_shown(
    const PageContext& ctx,
    const app::input::RosterEntry& entry
);

[[nodiscard]] std::string device_name_shown(
    const PrivacyMask& mask,
    const app::input::RosterEntry& entry
);

[[nodiscard]] std::string_view player_word(svc::PlayerIndex player) noexcept;

[[nodiscard]] svc::SettingId player_lock_key(svc::PlayerIndex player) noexcept;

class HdDevicesPlan final : public IHdPlan, public ISettingHost {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit HdDevicesPlan(const HdPlanInputs& in);
    HdDevicesPlan(const HdDevicesPlan&) = delete;
    HdDevicesPlan& operator=(const HdDevicesPlan&) = delete;

    PageId id() const override;
    std::string_view title() const override;
    std::span<const std::reference_wrapper<IRow>> rows() const override;
    RowCx row_cx() const override;
    Footnote footnote(const IRow& focused) const override;
    infra::Tally refusals() const noexcept override;

    void refresh(const SystemFacts& facts, const SessionFacts& session) override;

    ConnectDemand connect_demand() const override;

    Shown shown(svc::SettingId id) const override;
    void step(svc::SettingId id, CycleDir dir) override;
    Transition open(svc::SettingId id) override;
    void refuse() override;
    void set(svc::SettingId id, const svc::SettingEdit& edit) override;

private:
    class DeviceRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        DeviceRow(const HdDevicesPlan& plan, RowIndex at) noexcept : plan_(plan), at_(at) {}

        bool shown() const override;
        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;

    private:
        [[nodiscard]] infra::OptRef<const app::input::RosterEntry> entry_() const noexcept;
        const HdDevicesPlan& plan_;
        RowIndex at_;
    };

    void settle_() noexcept;

    PageContext& ctx_;
    SettingAccess access_;
    infra::Tally refusals_{};
    ISettingHost& host_{*this};
    bool absent_ = true;
    bool none_ = false;
    HdValueRow absent_row_{HdValueRow::Spec{.label = "Not available", .value = {}}};
    HdGatedRow absent_gate_{absent_row_, absent_};
    HdValueRow none_row_{HdValueRow::Spec{.label = "No controllers", .value = {}}};
    HdGatedRow none_gate_{none_row_, none_};
    std::vector<std::unique_ptr<IRow>> owned_;
    std::vector<std::reference_wrapper<IRow>> refs_;
};

}
