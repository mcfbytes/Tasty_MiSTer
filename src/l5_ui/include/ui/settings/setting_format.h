// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <optional>
#include <span>

#include "infra/fixed_str.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "os/raw_monotonic_clock.h"
#include "svc/config/setting_edit.h"
#include "svc/config/ini_scope.h"
#include "svc/config/setting_id.h"
#include "svc/config/setting_value.h"
#include "ui/confirm_host.h"
#include "ui/hd_plan.h"
#include "ui/settings/setting_choice.h"
#include "ui/settings/setting_group.h"
#include "ui/settings/setting_host.h"
#include "ui/transition.h"
#include "ui/types.h"

namespace mister::os {
class IClock;
}

namespace mister::ui {

class SettingsPort;
struct ConfirmLaunch;

using SettingValueLabel = infra::FixedStr<24, infra::StrFit::Clip>;

[[nodiscard]] SettingValueLabel setting_value_label(
    svc::SettingId id,
    const svc::SettingValue& value
);

[[nodiscard]] std::optional<svc::SettingValue> setting_stepped(
    svc::SettingId id,
    const svc::SettingValue& from,
    CycleDir dir
);

[[nodiscard]] std::span<const SettingChoice> setting_choices(svc::SettingId id);

[[nodiscard]] svc::SettingValue setting_choice_value(svc::SettingId id, const SettingChoice& row);

[[nodiscard]] bool setting_value_is_unwired(svc::SettingId id, const svc::SettingValue& value);

[[nodiscard]] bool setting_has_structured_editor(svc::SettingId id) noexcept;

[[nodiscard]] svc::SettingId setting_home_of(svc::SettingId id) noexcept;

[[nodiscard]] std::optional<SettingGroup> setting_group_of(svc::SettingId id) noexcept;

class SettingAccess final : private IConfirmHost {
    TASTY_SEAT_RESIDENT(Ui);

public:
    SettingAccess(
        infra::OptRef<SettingsPort> port,
        infra::OptRef<const os::IClock> clock,
        infra::OptRef<ConfirmLaunch> confirm
    ) noexcept
        : port_(port),
          clock_(clock),
          confirm_(confirm) {}

    SettingAccess(const SettingAccess&) = delete;
    SettingAccess& operator=(const SettingAccess&) = delete;

    [[nodiscard]] bool present() const noexcept;

    [[nodiscard]] infra::OptRef<SettingsPort> port() const noexcept { return port_; }

    [[nodiscard]] std::optional<os::RawMonotonicClock::time_point> now() const;

    [[nodiscard]] svc::SettingValue current(svc::SettingId id) const;
    [[nodiscard]] ISettingHost::Shown shown(svc::SettingId id) const;

    void step(svc::SettingId id, CycleDir dir);

    Transition open(svc::SettingId id);

    [[nodiscard]] std::optional<svc::SettingValue> untried(svc::SettingId id) const;

    void hold_untried(svc::SettingId id, const svc::SettingValue& value);

    Transition try_value(svc::SettingId id, const svc::IniScope& scope);

    Transition choose(svc::SettingId id, const svc::SettingValue& value);

    Transition reset(svc::SettingId id);

    [[nodiscard]] svc::SettingValue built_in(svc::SettingId id) const;

    bool write(svc::SettingId id, const svc::SettingEdit& edit);

    [[nodiscard]] Footnote footnote(const IRow& focused) const;

    void count_refusal() noexcept { refusals_.add(); }

    [[nodiscard]] infra::Tally refusals() const noexcept { return refusals_; }

private:
    struct Asked {
        svc::SettingId id = svc::SettingId::kCount;
        svc::SettingEdit edit{};
    };

    struct Untried {
        svc::SettingId id = svc::SettingId::kCount;
        svc::SettingValue value{};
    };

    [[nodiscard]] bool writable_(svc::SettingId id) const;

    Transition apply_(svc::SettingId id, const svc::SettingEdit& edit, bool pop_after);
    Transition on_confirm(RowIndex choice) override;

    infra::OptRef<SettingsPort> port_;
    infra::OptRef<const os::IClock> clock_;
    infra::OptRef<ConfirmLaunch> confirm_;
    infra::Tally refusals_{};
    std::optional<Asked> asked_{};
    std::optional<Untried> untried_{};
};

[[nodiscard]] Transition open_trial(
    SettingAccess& access,
    svc::SettingId id,
    const svc::SettingEdit& edit,
    const svc::IniScope& scope = svc::IniScope::global()
);

}
