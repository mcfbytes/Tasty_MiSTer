// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/core_name.h"
#include "app/types.h"
#include "cores/host_policy.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/telemetry.h"
#include "svc/input/joy_plan.h"
#include "svc/input/map_basis.h"

namespace mister::app {

struct CoreInputFacts {

    CoreInputFacts() noexcept = default;
    CoreName core{};
    CoreName conf_name{};
    svc::input::JoyPlan plan{};

    bool keyboard_first = false;

    infra::OptRef<const cores::HostPolicy> host{};

    bool loaded = false;

    [[nodiscard]] constexpr const cores::HostPolicy& policy() const noexcept {
        return cores::policy_of(host);
    }

    [[nodiscard]] svc::input::MapBasis map_basis() const noexcept {
        return svc::input::MapBasis::of(core.view(), policy().front_end, plan, conf_name.view());
    }
};

using CoreInputCell = xthread::Telemetry<CoreInputFacts, SeatTag::Ui>;

}
