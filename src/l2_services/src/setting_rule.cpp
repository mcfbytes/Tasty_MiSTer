// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/config/setting_rule.h"

#include <optional>
#include <string_view>

#include "infra/message_sum.h"
#include "svc/config/setting_read.h"
#include "svc/config_snapshot.h"

namespace mister::svc {
namespace {

[[nodiscard]] SettingNumber rule_reading(const ConfigValues& values, SettingId id) noexcept {
    const SettingValue v = setting_value_in(values, id);
    if (const std::optional<SettingNumber> n = v.as_number())
        return *n;
    return SettingNumber::saturated(v.as_text().value_or(std::string_view{}).size());
}

[[nodiscard]] bool passes(const SettingRule::ValueTest& test, SettingNumber reading) noexcept {
    switch (test.op) {
        case SettingRule::ValueTest::Op::Any:
            return true;
        case SettingRule::ValueTest::Op::Equals:
            return reading == test.operand;
        case SettingRule::ValueTest::Op::NotEquals:
            return reading != test.operand;
        case SettingRule::ValueTest::Op::Above:
            return reading > test.operand;
    }
    return false;
}

[[nodiscard]] SettingNumber reading_of(const SettingRule& r, const ConfigValues& values) noexcept {
    switch (r.reading) {
        case SettingRule::Reading::Field:
            break;
        case SettingRule::Reading::SignalOrdinal:
            return SettingNumber{values.vga_mode_int};
    }
    return rule_reading(values, r.other);
}

[[nodiscard]] SettingRuleState state_under(
    const SettingRule& r,
    const ConfigValues& values
) noexcept {
    const bool holds = passes(r.when, reading_of(r, values));
    switch (r.kind) {
        case SettingRule::Kind::Requires:
            if (!holds)
                return {.kind = SettingRuleState::Kind::BlockedBy, .by = r.other};
            break;
        case SettingRule::Kind::ForcedBy:
        case SettingRule::Kind::AliasOf:
            if (holds)
                return {.kind = SettingRuleState::Kind::OverriddenBy, .by = r.other};
            break;
    }
    return {};
}

}

SettingRuleStates evaluate_rules(const ConfigValues& values) noexcept {
    SettingRuleStates out{};

    for (const SettingRule& r : kSettingRules) {
        SettingRuleState& state = out[infra::ordinal(r.subject)];
        if (state.kind != SettingRuleState::Kind::InForce)
            continue;
        state = state_under(r, values);
    }
    return out;
}

SettingRuleStates evaluate_rules(const ConfigSnapshot& snapshot) noexcept {
    return evaluate_rules(snapshot.values());
}

}
