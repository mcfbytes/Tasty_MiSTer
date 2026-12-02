// SPDX-License-Identifier: GPL-3.0-or-later
#include "infra/seat.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "app/input/input_build.h"

#include <string_view>
#include <utility>

namespace mister::app::input {

InputBuild::InputBuild(const svc::Vfs& vfs, Ends ends, std::string_view input_dir)
    : ends_(ends),
      en_(svc::input::InputEnumerator::create(vfs, input_dir)) {

    if (auto e = en_.enumerate(); !e) {
        n_enum_fail_.add(1);
    }

    (void)en_.load_maps_for(svc::CoreSlug{}, false);

    {
        const SeatScope stands_in_for_diag{kSeat};
        if (auto loan = tx_.acquire())
            hand_over_(std::move(loan));
    }
}

void InputBuild::set_cfg_deadzone_rules(std::span<const svc::input::DeadzoneRule> rows) {
    en_.set_cfg_deadzone_rules(rows);
}

void InputBuild::hand_over_(DeviceTableLoans::Loan loan) {
    svc::input::DeviceTable t = en_.take_table();
    std::swap(*loan, t);
    tx_.send(std::move(loan));
}

bool InputBuild::rebind_round() {

    TASTY_SEAT_BODY(InputBuild);

    while (tx_.reap()) {
    }
    if (!hotplug_seen_.peek(ends_.hotplug))
        return false;

    auto loan = tx_.acquire();
    if (!loan) {
        rebuilds_refused_.add();
        return false;
    }

    (void)hotplug_seen_.take(ends_.hotplug);

    if (auto e = en_.enumerate(); !e) {
        n_enum_fail_.add(1);
    }
    {

        const CoreInputFacts facts = ends_.facts.sample().value;
        const cores::HostPolicy& host = facts.policy();
        const auto core = svc::CoreSlug::of(facts.core.view());
        if (!core)
            fatal(Error{Errc::bad_format, ERR_SITE(), 0}, "core name is not a slug");
        (void)en_.load_maps_for(
            *core,
            host.front_end,
            host.analog_reshape,
            facts.plan,
            host.stick_reach
        );
    }
    hand_over_(std::move(loan));
    rebuilds_done_.add();
    ends_.input_ctrl.kick();
    return true;
}

InputBuild::Counts InputBuild::counts() const noexcept {
    Counts c{};
    c.enumerate_failures = n_enum_fail_.get();
    c.devices = en_.stats().devices;
    c.rejected = en_.rejected_nodes();
    c.rebuilds_done = rebuilds_done_;
    c.rebuilds_refused = rebuilds_refused_;
    return c;
}

}
