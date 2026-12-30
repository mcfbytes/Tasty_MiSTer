// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "infra/message_sum.h"
#include "svc/config/setting_id.h"
#include "svc/config/setting_number.h"

namespace mister::svc {

struct ConfigValues;
class ConfigSnapshot;

struct SettingRule {
    enum class Kind : std::uint8_t { Requires, ForcedBy, AliasOf };

    struct ValueTest {
        enum class Op : std::uint8_t { Any, Equals, NotEquals, Above };
        Op op = Op::Any;
        SettingNumber operand{};
    };

    enum class Reading : std::uint8_t { Field, SignalOrdinal };

    SettingId subject = SettingId::kCount;
    Kind kind = Kind::Requires;
    SettingId other = SettingId::kCount;
    ValueTest when{};
    Reading reading = Reading::Field;
};

struct SettingRuleState {
    enum class Kind : std::uint8_t { InForce, OverriddenBy, BlockedBy };
    Kind kind = Kind::InForce;
    SettingId by = SettingId::kCount;
    friend constexpr bool operator==(SettingRuleState, SettingRuleState) = default;
};

using SettingRuleStates = std::array<SettingRuleState, kSettingCount>;

namespace rule_rows {
using I = SettingId;
using K = SettingRule::Kind;
using T = SettingRule::ValueTest;
using R = SettingRule::Reading;

inline constexpr SettingNumber kVgaYPbPr{1};
inline constexpr SettingNumber kVgaSubcarrier{4};

inline constexpr SettingNumber kDirectOn{1};
inline constexpr SettingNumber kDirectAuto{2};
inline constexpr SettingNumber kOn{1};
inline constexpr SettingNumber kLowLatency{2};
inline constexpr SettingNumber kZero{0};

[[nodiscard]] constexpr T equals(SettingNumber n) noexcept {
    return T{.op = T::Op::Equals, .operand = n};
}

[[nodiscard]] constexpr T not_equals(SettingNumber n) noexcept {
    return T{.op = T::Op::NotEquals, .operand = n};
}

[[nodiscard]] constexpr T above(SettingNumber n) noexcept {
    return T{.op = T::Op::Above, .operand = n};
}

inline constexpr auto kSettingRules = std::to_array<SettingRule>({

    {.subject = I::CompositeSync,
     .kind = K::ForcedBy,
     .other = I::VgaMode,
     .when = equals(kVgaSubcarrier),
     .reading = R::SignalOrdinal},
    {.subject = I::ForcedScandoubler,
     .kind = K::ForcedBy,
     .other = I::VgaMode,
     .when = equals(kVgaSubcarrier),
     .reading = R::SignalOrdinal},

    {.subject = I::VsyncAdjust,
     .kind = K::ForcedBy,
     .other = I::DirectVideo,
     .when = equals(kDirectOn)},

    {.subject = I::VsyncAdjustMethod,
     .kind = K::Requires,
     .other = I::VsyncAdjust,
     .when = equals(kLowLatency)},

    {.subject = I::VfilterDefault,
     .kind = K::Requires,
     .other = I::DirectVideo,
     .when = not_equals(kDirectOn)},
    {.subject = I::VfilterVerticalDefault,
     .kind = K::Requires,
     .other = I::DirectVideo,
     .when = not_equals(kDirectOn)},
    {.subject = I::VfilterScanlinesDefault,
     .kind = K::Requires,
     .other = I::DirectVideo,
     .when = not_equals(kDirectOn)},
    {.subject = I::VfilterInterlaceDefault,
     .kind = K::Requires,
     .other = I::DirectVideo,
     .when = not_equals(kDirectOn)},

    {.subject = I::HdmiLimited,
     .kind = K::ForcedBy,
     .other = I::DirectVideo,
     .when = equals(kDirectAuto)},
    {.subject = I::HdmiAudio96k,
     .kind = K::ForcedBy,
     .other = I::DirectVideo,
     .when = equals(kDirectAuto)},
    {.subject = I::CompositeSync,
     .kind = K::ForcedBy,
     .other = I::DirectVideo,
     .when = equals(kDirectAuto)},

    {.subject = I::VrrVesaFramerate,
     .kind = K::Requires,
     .other = I::VrrMode,
     .when = not_equals(kZero)},

    {.subject = I::VideoOff, .kind = K::Requires, .other = I::OsdTimeout, .when = above(kZero)},
    {.subject = I::VideoOffLogo, .kind = K::Requires, .other = I::VideoOff, .when = above(kZero)},

    {.subject = I::HdmiCecSleep, .kind = K::Requires, .other = I::HdmiOff, .when = above(kZero)},
    {.subject = I::HdmiCecWake, .kind = K::Requires, .other = I::HdmiOff, .when = above(kZero)},

    {.subject = I::HdmiCecSleep, .kind = K::Requires, .other = I::HdmiCec, .when = equals(kOn)},
    {.subject = I::HdmiCecWake, .kind = K::Requires, .other = I::HdmiCec, .when = equals(kOn)},
    {.subject = I::HdmiCecInputMode, .kind = K::Requires, .other = I::HdmiCec, .when = equals(kOn)},
    {.subject = I::HdmiCecPowerOn, .kind = K::Requires, .other = I::HdmiCec, .when = equals(kOn)},
    {.subject = I::HdmiCecClock, .kind = K::Requires, .other = I::HdmiCec, .when = equals(kOn)},

    {.subject = I::OsdLockTime, .kind = K::Requires, .other = I::OsdLock, .when = above(kZero)},

    {.subject = I::BootcoreTimeout,
     .kind = K::Requires,
     .other = I::Bootcore,
     .when = above(kZero)},

    {.subject = I::HdrMaxNits, .kind = K::Requires, .other = I::Hdr, .when = above(kZero)},
    {.subject = I::HdrAvgNits, .kind = K::Requires, .other = I::Hdr, .when = above(kZero)},

    {.subject = I::NtscMode,
     .kind = K::Requires,
     .other = I::VgaMode,
     .when = above(kVgaYPbPr),
     .reading = R::SignalOrdinal},
    {.subject = I::NtscMode,
     .kind = K::Requires,
     .other = I::VgaMode,
     .when = not_equals(kVgaSubcarrier),
     .reading = R::SignalOrdinal},

    {.subject = I::Ypbpr, .kind = K::AliasOf, .other = I::VgaMode, .reading = R::SignalOrdinal},
});
}

using rule_rows::kSettingRules;

[[nodiscard]] SettingRuleStates evaluate_rules(const ConfigValues& values) noexcept;
[[nodiscard]] SettingRuleStates evaluate_rules(const ConfigSnapshot& snapshot) noexcept;

consteval bool setting_rules_name_keys() {
    for (const SettingRule& r : kSettingRules)
        if (r.subject == SettingId::kCount || r.other == SettingId::kCount || r.subject == r.other)
            return false;
    return true;
}

static_assert(setting_rules_name_keys(), "a SettingRule names two different existing keys");

consteval bool setting_rules_read_signal_type_as_ordinal() {
    for (const SettingRule& r : kSettingRules)
        if ((r.other == SettingId::VgaMode) != (r.reading == SettingRule::Reading::SignalOrdinal))
            return false;
    return true;
}

static_assert(setting_rules_read_signal_type_as_ordinal(), "a VGA_MODE rule reads its text length");

consteval bool setting_rules_are_acyclic() {
    enum class Mark : std::uint8_t { Unseen, OnWalk, Done };
    std::array<Mark, kSettingCount> mark{};
    std::array<std::size_t, kSettingCount> stack{};
    for (std::size_t root = 0; root < kSettingCount; ++root) {
        if (mark[root] != Mark::Unseen)
            continue;
        std::size_t depth = 0;
        stack[depth++] = root;
        while (depth != 0) {
            const std::size_t at = stack[depth - 1];
            if (mark[at] == Mark::Unseen)
                mark[at] = Mark::OnWalk;
            bool pushed = false;
            for (const SettingRule& r : kSettingRules) {
                if (r.kind == SettingRule::Kind::AliasOf)
                    continue;
                if (infra::ordinal(r.subject) != at)
                    continue;
                const std::size_t next = infra::ordinal(r.other);
                if (mark[next] == Mark::OnWalk)
                    return false;
                if (mark[next] == Mark::Unseen) {
                    stack[depth++] = next;
                    pushed = true;
                    break;
                }
            }
            if (!pushed) {
                mark[at] = Mark::Done;
                --depth;
            }
        }
    }
    return true;
}

static_assert(setting_rules_are_acyclic(), "the Requires/ForcedBy couplings form a cycle");

}
