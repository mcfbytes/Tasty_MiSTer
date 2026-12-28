// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "infra/error.h"
#include "infra/opt_ref.h"
#include "svc/core_slug.h"
#include "infra/prelude.h"
#include "svc/input/controller_db.h"
#include "svc/input/deadzone_rule.h"
#include "svc/input/device_match.h"
#include "svc/input/device_roles.h"
#include "svc/input/device_table.h"
#include "svc/input/input_device.h"
#include "svc/input/joy_plan.h"
#include "svc/input/key_layer.h"
#include "svc/input/joycon_pairs.h"
#include "svc/input/map_store.h"
#include "svc/input/no_merge_rule.h"
#include "svc/types.h"
#include "infra/seat.h"
#include "infra/tally.h"

namespace mister::svc {
class Vfs;
}

namespace mister::svc::input {

class IAnalogReshape;

inline constexpr std::string_view kDefaultInputDir = "/dev/input";

class InputEnumerator {
    TASTY_SEAT_RESIDENT(Diag);

public:
    [[nodiscard]] static InputEnumerator create(const Vfs& storage, std::string_view input_dir);

    [[nodiscard]] Ex<void> enumerate();

    bool admit_and_adopt(InputDevice&& dev);
    [[nodiscard]] Ex<void> resolve_identities();

    void apply_deadzones() noexcept;

    [[nodiscard]] Ex<void> load_maps_for(
        CoreSlug core,
        bool front_end,
        infra::OptRef<const IAnalogReshape> reshape = std::nullopt,
        const JoyPlan& joy = JoyPlan{},
        StickReach reach = StickReach::Symmetric,
        CoreNames names = {}
    );

    const DeviceTable& table() const noexcept { return table_; }

    DeviceTable& table() noexcept { return table_; }

    [[nodiscard]] DeviceTable take_table() noexcept;

    const std::string& input_dir() const noexcept { return input_dir_; }

    void set_cfg_no_merge_rules(std::span<const NoMergeRule> rows);

    void set_cfg_deadzone_rules(std::span<const DeadzoneRule> rows, DpadThreshold edge);
    void set_spinner(SpinnerPolicy spinner) noexcept;

    void set_unique_mapping(std::span<const VidPidKey> rows);

    void set_keyboard_rules(KeyboardRules rules) noexcept { keyboard_ = rules; }

    void set_role_rules(DeviceRoleRules rules) noexcept { roles_ = rules; }

    void answer(const JoyConAsk& ask) noexcept { joycons_.answer(ask); }

    const JoyPlan& joy_plan() const noexcept { return joy_plan_; }

    infra::OptRef<const IAnalogReshape> analog_reshape() const noexcept { return reshape_; }

    const MapStore& maps() const noexcept { return maps_; }

    struct Stats {
        infra::Tally devices{};
        infra::Tally mouse_fixups{};
        infra::Tally empty_id_skips{};
        infra::Tally overflow{};
        infra::Tally rejected{};
    };

    const Stats& stats() const noexcept { return stats_; }

    infra::Tally rejected_nodes() const noexcept { return stats_.rejected; }

private:
    friend struct InputEnumeratorTestAccess;

    InputEnumerator(const Vfs& storage, std::string_view input_dir) noexcept
        : maps_(storage),
          db_(storage),
          input_dir_(input_dir) {}

    void install_maps_(InputDevice& d, std::string_view core, const JoyPlan& joy, CoreNames names);

    void bind_engines_(InputDevice& d, std::string_view core);

    DeviceTable table_{};
    MapStore maps_;
    ControllerDb db_{};
    std::string input_dir_;
    std::vector<NoMergeRule> cfg_no_merge_;
    std::vector<DeadzoneRule> cfg_deadzone_;
    DpadThreshold cfg_dpad_threshold_{};
    JoyPlan joy_plan_{};
    infra::OptRef<const IAnalogReshape> reshape_;
    std::vector<VidPidKey> unique_rows_;
    SpinnerPolicy spinner_{};
    KeyboardRules keyboard_{};
    DeviceRoleRules roles_{};
    JoyConPairs joycons_{};
    Stats stats_{};
};

}
