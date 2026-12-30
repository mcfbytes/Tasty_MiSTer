// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "app/input/device_roster.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "os/deadline.h"
#include "os/raw_monotonic_clock.h"
#include "svc/config/setting_edit.h"
#include "svc/config/setting_id.h"
#include "svc/config/setting_number.h"
#include "svc/types.h"
#include "ui/hd_rows/hd_row_plan.h"
#include "ui/hd_rows/state_row.h"
#include "ui/settings/setting_format.h"
#include "ui/settings/setting_host.h"

namespace mister::ui {

struct HdPlanInputs;
struct PageContext;
class SettingsPort;

[[nodiscard]] std::optional<svc::SettingNumber> device_deadzone(
    const SettingsPort& port,
    const app::input::RosterEntry& e
);

struct HdDeviceState final : public ISettingHost {
    TASTY_SEAT_RESIDENT(Ui);

    explicit HdDeviceState(const HdPlanInputs& in);
    HdDeviceState(const HdDeviceState&) = delete;
    HdDeviceState& operator=(const HdDeviceState&) = delete;

    Shown shown(svc::SettingId id, const PageView& at) const override;
    void step(svc::SettingId id, CycleDir dir, PageCall& at) override;
    Transition open(svc::SettingId id, PageCall& at) override;
    void refuse() override;
    void set(svc::SettingId id, const svc::SettingEdit& edit, PageCall& at) override;
    using EntryIndex = svc::SettingEdit::EntryIndex;

    enum class Fact : std::uint8_t {
        Kind,
        Connection,
        Ids,
        Map,
        Player,
        Battery,
        Test,
        Define,
        Lock,
        Spinner,
        Separate,
        OwnMap,
        DeadZone,
        UseJoystick,
        Forget,
        Count,
    };

    class FactRow final : public IStateRow<HdDeviceState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit FactRow(Fact fact) noexcept : fact_(fact) {}

        bool shown(const HdDeviceState&, const RowView& cx) const override;
        app::hd::PageDescription::Row describe(
            const HdDeviceState&,
            const RowView& cx
        ) const override;
        Transition select(HdDeviceState&, const RowCx& cx) override;
        Transition step(HdDeviceState&, CycleDir dir, const RowCx& cx) override;

    private:
        Fact fact_;
    };

    struct Lock {
        svc::PlayerIndex player{};
        EntryIndex at{};
    };

    [[nodiscard]] infra::OptRef<const app::input::RosterEntry> entry_(
        const PageView& at
    ) const noexcept;
    [[nodiscard]] bool fact_shown_(Fact fact, const PageView& at) const;
    [[nodiscard]] app::hd::PageDescription::Row fact_row_(Fact fact, const PageView& at) const;
    Transition fact_select_(Fact fact, PageCall& at);
    void fact_step_(Fact fact, CycleDir dir, PageCall& at);

    [[nodiscard]] std::optional<EntryIndex> entry_at_(
        svc::SettingId id,
        std::string_view text,
        const PageView& at
    ) const;
    [[nodiscard]] std::optional<Lock> lock_(const PageView& at) const;
    [[nodiscard]] bool spinner_on_(const PageView& at) const;

    bool write_entry_(svc::SettingId id, const svc::SettingEdit& edit, PageCall& at);
    [[nodiscard]] bool list_busy_(const PageView& at) const;
    void settle_(PageCall& at);
    svc::KeyHash device_{};
    SettingAccess access_;
    infra::Tally refusals_{};
    std::string title_;
    svc::PlayerIndex lock_target_{};
    svc::SettingNumber deadzone_{};

    bool wheel_ = false;
    std::optional<os::Deadline> forget_until_{};
    std::optional<svc::SettingNumber> deadzone_pending_{};
    std::optional<os::Deadline> list_until_{};
    enum class Gate : std::uint8_t { Wheel };

    [[nodiscard]] bool open(Gate) const noexcept {
        TASTY_SEAT_BODY(HdDeviceState);
        return wheel_;
    }
};

class HdDevicePlan final : public HdRowPlan<HdDeviceState> {
    TASTY_SEAT_RESIDENT(Ui);

public:
    Footnote row_footnote(RowIndex i, const PageView& at) const override;
    explicit HdDevicePlan(const HdPlanInputs& in);
    HdDevicePlan(const HdDevicePlan&) = delete;
    HdDevicePlan& operator=(const HdDevicePlan&) = delete;
    PageId id() const override;
    std::string_view title() const override;
    infra::Tally refusals() const noexcept override;
    std::optional<Transition> answer(const PopupAnswer& answer, PageCall& at) override;

    void refresh(PageCall& at) override;

    ConnectDemand connect_demand() const override;
};

}
