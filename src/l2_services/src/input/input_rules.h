// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "infra/fixed_str.h"
#include "infra/prelude.h"
#include "infra/tally.h"
#include "svc/input/admission_rule.h"
#include "svc/input/analog_xy.h"
#include "svc/input/button_map.h"
#include "svc/input/deadzone_rule.h"
#include "svc/input/device_facts.h"
#include "svc/input/device_match.h"
#include "svc/input/held_keys.h"
#include "svc/input/joy_plan.h"
#include "svc/input/mouse_fixup_rule.h"
#include "svc/input/no_merge_rule.h"
#include "svc/input/packed_keys.h"
#include "svc/input/stick_cal.h"
#include "svc/input/unique_map_name.h"
#include "svc/types.h"

namespace mister::svc::input::rules {

using FactsSpan = std::span<DeviceFacts* const>;

struct MergeStats {
    infra::Tally merged{};
    infra::Tally mouse_fixups{};
    infra::Tally empty_id_skips{};
    infra::Tally mssp{};
};

inline constexpr VidPidKey kVidPidEndRow = VidPidKey{};

struct UniquePolicy {
    bool force = false;
    bool all = false;

    std::span<const VidPidKey> vidpids{};
};

inline constexpr std::uint32_t kDjb2Seed = 5381u;
inline constexpr std::uint32_t kDjb2Step = 33u;

inline constexpr std::size_t kNameSumChars = 128;

inline constexpr std::string_view kSpinnerSuffix = "_sp";

std::uint32_t str_hash(std::string_view s, std::uint32_t seed = kDjb2Seed);

void derive_idstr(DeviceFacts& slot);

bool wants_unique_mapping(const DeviceIdentity& id, const UniquePolicy& pol);

using input::UniqueMapName;
UniqueMapName unique_mapping_name(const DeviceIdentity& id, const UniquePolicy& pol) noexcept;

unsigned apply_proc_devices(std::string_view proc_text, FactsSpan slots);

bool bt_eligible(const DeviceFacts& slot) noexcept;

void make_unique(FactsSpan slots, const DeviceMatch& match);

void apply_no_merge(FactsSpan slots, std::span<const NoMergeRule> extra);

MergeStats merge_by_id(FactsSpan slots);
MergeStats fixup_mouse_nodes(FactsSpan slots, const SpinnerPolicy& spin);

MergeStats resolve_identities(
    FactsSpan slots,
    std::string_view proc_text,
    std::span<const NoMergeRule> extra,
    const SpinnerPolicy& spin
);

bool is_mouse_node(std::string_view devname);

std::string map_filename(std::string_view core, const DeviceIdentity& id, MapKind kind, bool mod);

std::string port_map_filename(std::string_view core, const DeviceIdentity& id, MapKind kind);

struct MapPaths {
    std::string primary;
    std::string fallback;
};

MapPaths map_paths(std::string_view name, MapKind kind);

bool is_diagonal(AnalogXy in);

struct DeadzoneParams {
    Deadzone deadzone{};
    StickCal learned{};
    std::int32_t min_out = -AnalogXy::kAxisMax;
};

AnalogXy apply_deadzone(AnalogXy in, const DeadzoneParams& p);

Deadzone deadzone_class(QuirkId quirk);

Deadzone deadzone_for(const DeviceFacts& dev, std::span<const DeadzoneRule> cfg);

SysWords default_sys_map();

WireWords derive_joy_map(const SysWords& sys_map, bool axis_emu, const JoyPlan& plan = {});

WireWords derive_menu_map(const SysWords& sys_map, bool axis_keys);

JoyMask mask_for(std::span<const PackedKeys> joy_map, const HeldKeys& down);

}
