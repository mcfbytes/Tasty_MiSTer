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

struct PageContext;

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
    SettingAccess() = default;
    SettingAccess(const SettingAccess&) = delete;
    SettingAccess& operator=(const SettingAccess&) = delete;

    [[nodiscard]] bool present(const PageView& at) const noexcept;

    [[nodiscard]] std::optional<os::RawMonotonicClock::time_point> now(const PageView& at) const;

    [[nodiscard]] svc::SettingValue current(svc::SettingId id, const PageView& at) const;
    [[nodiscard]] ISettingHost::Shown shown(svc::SettingId id, const PageView& at) const;

    void step(svc::SettingId id, CycleDir dir, PageCall& at);

    Transition open(svc::SettingId id, PageCall& at);

    [[nodiscard]] std::optional<svc::SettingValue> untried(svc::SettingId id) const;

    void hold_untried(svc::SettingId id, const svc::SettingValue& value, PageCall& at);

    Transition try_value(svc::SettingId id, const svc::IniScope& scope, PageCall& at);

    [[nodiscard]] Transition open_trial(
        svc::SettingId id,
        const svc::SettingEdit& edit,
        const svc::IniScope& scope,
        PageCall& at
    );

    Transition choose(svc::SettingId id, const svc::SettingValue& value, PageCall& at);

    Transition reset(svc::SettingId id, PageCall& at);

    [[nodiscard]] svc::SettingValue built_in(svc::SettingId id) const;

    bool write(svc::SettingId id, const svc::SettingEdit& edit, PageCall& at);

    [[nodiscard]] Footnote footnote(std::optional<RowKey> focused, const PageView& at) const;

    [[nodiscard]] std::optional<Transition> answer(const PopupAnswer& answer, PageCall& at);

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

    AskId ticket_{};
    [[nodiscard]] bool writable_(svc::SettingId id, const PageView& at) const;

    Transition apply_(
        svc::SettingId id,
        const svc::SettingEdit& edit,
        bool pop_after,
        PageCall& at
    );
    Transition on_confirm(RowIndex choice, PageCall& at) override;
    infra::Tally refusals_{};
    std::optional<Asked> asked_{};
    std::optional<Untried> untried_{};
};

}
