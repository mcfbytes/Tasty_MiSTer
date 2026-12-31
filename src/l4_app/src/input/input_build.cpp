// SPDX-License-Identifier: GPL-3.0-or-later
#include "infra/seat.h"
#include "infra/prelude.h"
#include "app/input/input_build.h"
#include "app/core_name.h"

#include <string_view>
#include <utility>

namespace mister::app::input {
namespace {

static_assert(
    svc::input::MapBasis::kStemCap == CoreName::kBufSize,
    "a shorter basis would call two core names one and skip the second one's walk"
);

}

InputBuild::InputBuild(const svc::Vfs& vfs, Ends ends, std::string_view input_dir)
    : ends_(std::move(ends)),
      en_(svc::input::InputEnumerator::create(vfs, input_dir)) {

    (void)take_rules_();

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

void InputBuild::latch_rules() noexcept {
    if (take_rules_())
        rules_rebuild_owed_ = true;
}

bool InputBuild::take_rules_() {
    if (!ends_.rules || !rules_reader_.take_if_changed(*ends_.rules, incoming_))
        return false;
    const bool moved = !incoming_.enumerates_as(rules_);
    rules_ = incoming_;
    if (!moved)
        return false;
    en_.set_cfg_no_merge_rules(rules_.no_merge.rules());
    en_.set_spinner(rules_.spinner);
    en_.set_unique_mapping(rules_.unique_mapping.listed());
    en_.set_keyboard_rules(rules_.keyboard);
    en_.set_role_rules(rules_.roles);
    en_.set_cfg_deadzone_rules(rules_.deadzone_rules(), rules_.dpad_threshold);
    return true;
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
    if (take_rules_())
        rules_rebuild_owed_ = true;
    const bool hotplug = hotplug_seen_.peek(ends_.hotplug);
    if (!hotplug && !rules_rebuild_owed_)
        return false;

    auto loan = tx_.acquire();
    if (!loan) {
        rebuilds_refused_.add();
        return false;
    }

    if (hotplug)
        (void)hotplug_seen_.take(ends_.hotplug);
    rules_rebuild_owed_ = false;
    core_walk_owed_ = false;

    if (ends_.joycon_ask) {
        if (const auto ask = joycon_reader_.take_if_changed(*ends_.joycon_ask))
            en_.answer(*ask);
    }
    if (auto e = en_.enumerate(); !e) {
        n_enum_fail_.add(1);
    }
    {

        const CoreInputFacts facts = ends_.facts.sample().value;
        const cores::HostPolicy& host = facts.policy();
        const auto core = svc::CoreSlug::of(facts.core.view());
        (void)en_.load_maps_for(
            core,
            host.front_end,
            host.analog_reshape,
            facts.plan,
            host.stick_reach,
            {.core = facts.core.view(), .conf = facts.conf_name.view()}
        );
        walked_ = facts.map_basis();
    }
    hand_over_(std::move(loan));
    rebuilds_done_.add();
    ends_.input_ctrl.kick();
    return true;
}

bool InputBuild::rebind_on_core() {
    TASTY_SEAT_BODY(InputBuild);
    if (core_reader_.take_if_changed(ends_.facts, core_facts_))
        core_walk_owed_ = core_facts_.map_basis() != walked_;
    return core_walk_owed_ && rebind_round();
}

InputBuild::Counts InputBuild::counts() const noexcept {
    Counts c{};
    c.enumerate_failures = infra::Tally{n_enum_fail_.get()};
    c.devices.set(infra::Tally{en_.stats().devices});
    c.rejected = infra::Tally{en_.rejected_nodes()};
    c.rebuilds_done = rebuilds_done_;
    c.rebuilds_refused = rebuilds_refused_;
    return c;
}

}
