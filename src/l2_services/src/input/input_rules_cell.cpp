// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/input/input_rules_cell.h"

#include <algorithm>
#include <cstddef>
#include <string_view>
#include <type_traits>

#include "infra/ascii.h"
#include "input_rules.h"

namespace mister::svc::input {

namespace {

constexpr const char* kNoMergeSingleWhy = "MiSTer.ini NO_MERGE_VID / NO_MERGE_PID";
constexpr const char* kNoMergeListWhy = "MiSTer.ini NO_MERGE_VIDPID";

static_assert(std::extent_v<decltype(ConfigValues::controller_deadzone)> == kDeadzoneRows);
static_assert(std::extent_v<decltype(ConfigValues::player_controller)> == kMaxPlayers);
static_assert(std::extent_v<decltype(ConfigValues::player_controller), 1> == kLocksPerPlayer);
static_assert(std::extent_v<decltype(ConfigValues::player_controller), 2> == kLockPatternChars + 1);

}

KeyList KeyList::of_cfg(std::span<const std::uint32_t, kCfgKeyRows + 1> words) noexcept {
    KeyList out{};
    const std::size_t count = std::min<std::size_t>(words[0], kCfgKeyRows);
    for (std::size_t i = 0; i < count; ++i) {
        const VidPidKey key{words[i + 1]};
        if (key == rules::kVidPidEndRow)
            break;
        out.keys[i] = key;
    }
    return out;
}

bool KeyList::lists(VidPidKey key) const noexcept {
    return std::ranges::find(listed(), key) != listed().end();
}

std::span<const VidPidKey> KeyList::listed() const noexcept {
    const auto end = std::find(keys.begin(), keys.end(), rules::kVidPidEndRow);
    return {keys.begin(), end};
}

std::vector<NoMergeRule> NoMergeCfg::rules() const {
    const std::span<const VidPidKey> rows = vidpids.listed();
    std::vector<NoMergeRule> out;
    out.reserve(rows.size() + 1);
    if (vid != kAnyVid) {
        const MatchArity arity = pid == kAnyPid ? MatchArity::VidOnly : MatchArity::VidAndPid;
        out.push_back(
            NoMergeRule{.match = {.vid = vid, .pid = pid, .arity = arity}, .why = kNoMergeSingleWhy}
        );
    }
    for (const VidPidKey key : rows) {
        out.push_back(
            NoMergeRule{
                .match = {.vid = key.vid(), .pid = key.pid(), .arity = MatchArity::VidAndPid},
                .why = kNoMergeListWhy
            }
        );
    }
    return out;
}

std::optional<PlayerIndex> PlayerLocks::player_for(const Probe& device) const noexcept {
    std::optional<PlayerIndex> out;
    for (const PlayerIndex player : kPlayers) {
        for (const LockPattern& pattern : lists[player]) {
            if (pattern.empty())
                break;
            const std::string_view text = pattern.view();
            if (infra::icontains(device.id, text)
                || infra::icontains(device.sysfs, text)
                || infra::icontains(device.unique, text)) {
                out = player;
                break;
            }
        }
    }
    return out;
}

bool PlayerLocks::empty() const noexcept {
    return std::all_of(lists.begin(), lists.end(), [](const List& list) {
        return list.front().empty();
    });
}

std::span<const DeadzoneRule> InputRules::deadzone_rules() const noexcept {
    const auto end = std::find_if(deadzones.begin(), deadzones.end(), [](const DeadzoneRule& r) {
        return r.match.uid.empty();
    });
    return {deadzones.begin(), end};
}

bool InputRules::enumerates_as(const InputRules& other) const noexcept {
    return std::ranges::equal(deadzone_rules(), other.deadzone_rules())
        && dpad_threshold == other.dpad_threshold
        && no_merge.vid == other.no_merge.vid
        && no_merge.pid == other.no_merge.pid
        && std::ranges::equal(no_merge.vidpids.listed(), other.no_merge.vidpids.listed())
        && spinner == other.spinner
        && std::ranges::equal(unique_mapping.listed(), other.unique_mapping.listed())
        && keyboard == other.keyboard
        && roles.enumerates_as(other.roles);
}

UniqueMapName forced_unique_name(const DeviceIdentity& id, const KeyList& rows) noexcept {
    return rules::unique_mapping_name(
        id,
        rules::UniquePolicy{.force = true, .vidpids = rows.listed()}
    );
}

bool bt_idle_eligible(const DeviceFacts& facts) noexcept {
    return rules::bt_eligible(facts);
}

InputRules parse_input_rules(const ConfigSnapshot& cfg) {
    InputRules out{};

    auto next_rule = out.deadzones.begin();
    const ConfigSnapshot::DeadzoneRows deadzone_rows = cfg.deadzone_rows();
    for (const std::string_view line : deadzone_rows) {
        if (line.empty())
            break;
        if (const auto rule = parse_deadzone_rule(line))
            *next_rule++ = *rule;
    }

    out.dpad_threshold = DpadThreshold::of_key(cfg.dpad_threshold_ini());
    out.no_merge.vid = cfg.no_merge_vid();
    out.no_merge.pid = cfg.no_merge_pid();
    out.no_merge.vidpids = KeyList::of_cfg(cfg.no_merge_vidpid_ini());
    out.spinner = SpinnerPolicy{.vid = cfg.spinner_vid(), .pid = cfg.spinner_pid()};
    out.unique_mapping = KeyList::of_cfg(cfg.controller_unique_mapping_ini());

    const ConfigSnapshot::PlayerRows player_rows = cfg.player_controller_rows();
    for (std::size_t i = 0; i < kMaxPlayers; ++i) {
        PlayerLocks::List& list = out.locks.lists[kPlayers[i]];
        auto next_lock = list.begin();
        for (const std::string_view text : player_rows[i]) {
            if (text.empty() || !next_lock->assign(text))
                break;
            ++next_lock;
        }
    }

    out.bt_idle = BtIdleMinutes::clamped(cfg.bt_auto_disconnect_ini());
    out.rumble = cfg.rumble();
    out.confirm = cfg.menu_confirm();
    out.keyboard = parse_keyboard_rules(cfg);
    out.autofire = parse_autofire_rules(cfg);
    out.pointer = parse_pointer_rules(cfg);
    out.roles = parse_role_rules(cfg);
    return out;
}

}
