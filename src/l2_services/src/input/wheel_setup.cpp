// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/input/wheel_setup.h"

#include <linux/input.h>

#include <cstdint>
#include <limits>
#include <string_view>

#include "infra/path_text.h"
#include "os/ff_effect_id.h"
#include "os/small_file.h"
#include "svc/input/device_roles.h"
#include "svc/input/input_device.h"
#include "svc/input/wheel_types.h"

namespace mister::svc::input {

namespace {

[[nodiscard]] ff_effect make_wheel_spring(WheelForce force) noexcept {
    ff_effect e{};
    e.type = FF_SPRING;
    os::FfEffectId{}.stamp_into(e);
    ff_condition_effect& c = e.u.condition[0];
    force.ff_level().saturate(c);
    c.right_coeff = std::numeric_limits<std::int16_t>::max();
    c.left_coeff = std::numeric_limits<std::int16_t>::max();
    e.u.condition[1] = c;
    return e;
}

void write_wheel_range(std::string_view sysfs, WheelRange range) noexcept {
    constexpr std::string_view kSysRoot = "/sys";
    constexpr std::string_view kRangeLeaf = "/device/range";
    if (!range.set() || sysfs.empty())
        return;
    infra::PathText path{};
    if (!path.assign(kSysRoot) || !path.append(sysfs) || !path.append(kRangeLeaf))
        return;
    (void)os::write_small_file(path.c_str(), range.text().view());
}

}

void apply_wheel_setup(InputDevice& d, const DeviceRoleRules& rules) noexcept {
    switch (wheel_centring_of(VidPidKey::of(d.identity().vid, d.identity().pid))) {
        case WheelCentring::None:
            return;
        case WheelCentring::Autocentre:
            (void)d.set_autocentre(rules.wheel_force);
            break;
        case WheelCentring::Spring:
            (void)d.hold_spring(make_wheel_spring(rules.wheel_force));
            break;
    }
    write_wheel_range(d.sysfs(), rules.wheel_range);
}

}
