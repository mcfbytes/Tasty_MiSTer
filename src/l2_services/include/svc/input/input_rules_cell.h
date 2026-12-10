// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "infra/fixed_str.h"
#include "infra/indexed_array.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/telemetry.h"
#include "svc/config_snapshot.h"
#include "svc/input/autofire_rules.h"
#include "svc/input/bt_idle_minutes.h"
#include "svc/input/deadzone_rule.h"
#include "svc/input/device_facts.h"
#include "svc/input/device_roles.h"
#include "svc/input/key_layer.h"
#include "svc/input/key_list.h"
#include "svc/input/no_merge_rule.h"
#include "svc/input/player_locks.h"
#include "svc/input/pointer_rules.h"
#include "svc/input/spinner_policy.h"
#include "svc/input/vid_pid_key.h"
#include "svc/types.h"

namespace mister::svc::input {

inline constexpr std::size_t kDeadzoneRows = 32;

struct NoMergeCfg {
    Vid vid{};
    Pid pid{};
    KeyList vidpids{};

    [[nodiscard]] std::vector<NoMergeRule> rules() const;
};

enum class MenuConfirm : std::uint8_t { South, East };

struct InputRules {
    std::array<DeadzoneRule, kDeadzoneRows> deadzones{};
    NoMergeCfg no_merge{};
    SpinnerPolicy spinner{};
    KeyList unique_mapping{};
    PlayerLocks locks{};
    BtIdleMinutes bt_idle{};
    bool rumble = true;
    MenuConfirm confirm = MenuConfirm::South;
    KeyboardRules keyboard{};
    AutofireRules autofire{};
    PointerRules pointer{};
    DeviceRoleRules roles{};

    [[nodiscard]] std::span<const DeadzoneRule> deadzone_rules() const noexcept;

    [[nodiscard]] bool enumerates_as(const InputRules& other) const noexcept;
};

inline constexpr std::size_t kUniqueNameChars = 127;
using UniqueMapName = FixedStr<kUniqueNameChars + 1, StrFit::Clip>;

[[nodiscard]] UniqueMapName forced_unique_name(
    const DeviceIdentity& id,
    const KeyList& rows
) noexcept;

[[nodiscard]] InputRules parse_input_rules(const ConfigSnapshot& cfg);

[[nodiscard]] bool bt_idle_eligible(const DeviceFacts& facts) noexcept;

using InputRulesCell = xthread::Telemetry<InputRules, SeatTag::Main>;

}
