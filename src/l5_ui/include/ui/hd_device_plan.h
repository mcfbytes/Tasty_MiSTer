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

#include "app/input/device_roster.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "os/raw_monotonic_clock.h"
#include "svc/config/setting_edit.h"
#include "svc/config/setting_id.h"
#include "svc/config/setting_number.h"
#include "svc/types.h"
#include "ui/hd_plan.h"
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

class HdDevicePlan final : public IHdPlan, public ISettingHost {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit HdDevicePlan(const HdPlanInputs& in);
    HdDevicePlan(const HdDevicePlan&) = delete;
    HdDevicePlan& operator=(const HdDevicePlan&) = delete;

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

    class FactRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        FactRow(HdDevicePlan& plan, Fact fact) noexcept : plan_(plan), fact_(fact) {}

        bool shown() const override;
        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;
        Transition step(CycleDir dir, const RowCx&) override;

    private:
        HdDevicePlan& plan_;
        Fact fact_;
    };

    struct Lock {
        svc::PlayerIndex player{};
        EntryIndex at{};
    };

    [[nodiscard]] infra::OptRef<const app::input::RosterEntry> entry_() const noexcept;
    [[nodiscard]] bool fact_shown_(Fact fact) const;
    [[nodiscard]] app::hd::PageDescription::Row fact_row_(Fact fact) const;
    Transition fact_select_(Fact fact);
    void fact_step_(Fact fact, CycleDir dir);

    [[nodiscard]] std::optional<EntryIndex> entry_at_(
        svc::SettingId id,
        std::string_view text
    ) const;
    [[nodiscard]] std::optional<Lock> lock_() const;
    [[nodiscard]] bool spinner_on_() const;

    bool write_entry_(svc::SettingId id, const svc::SettingEdit& edit);
    [[nodiscard]] bool list_busy_() const;
    void settle_();

    PageContext& ctx_;
    svc::KeyHash device_{};
    SettingAccess access_;
    infra::Tally refusals_{};
    ISettingHost& host_{*this};
    std::string title_;
    svc::PlayerIndex lock_target_{};
    svc::SettingNumber deadzone_{};

    bool wheel_ = false;
    std::optional<os::RawMonotonicClock::time_point> forget_until_{};
    std::optional<svc::SettingNumber> deadzone_pending_{};
    std::optional<os::RawMonotonicClock::time_point> list_until_{};
    std::vector<std::unique_ptr<IRow>> inner_;
    std::vector<std::unique_ptr<IRow>> owned_;
    std::vector<std::reference_wrapper<IRow>> refs_;
};

}
