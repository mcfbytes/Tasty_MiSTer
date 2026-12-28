// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/input/input_enumerator.h"

#include "svc/input/advanced_map.h"
#include "svc/input/gun.h"
#include "svc/input/admission_rule.h"
#include "svc/input/analog_reshape.h"
#include "svc/input/button_map.h"
#include "svc/input/map_basis.h"
#include "svc/input/packed_keys.h"
#include "svc/input/spinner_mouse.h"
#include "svc/input/wheel_setup.h"
#include "svc/vfs.h"

#include <cstddef>
#include <optional>
#include <span>
#include <utility>

#include "infra/error.h"
#include "infra/prelude.h"
#include "input_rules.h"
#include "os/dir_walk.h"
#include "os/file_create.h"
#include "os/write_all.h"

namespace mister::svc::input {

namespace {

constexpr std::string_view kProcDevices = "/proc/bus/input/devices";

[[nodiscard]] Ex<std::string> read_all(std::string_view path) {
    const std::string name(path);
    const auto opened = os::open_existing(name.c_str(), os::OpenFlags::read_only());
    if (!opened)
        return std::unexpected(opened.error().refusal(Errc::os, ERR_SITE()));
    std::string out;
    char buf[4096];
    while (true) {
        const auto got = os::read_all(*opened, std::as_writable_bytes(std::span{buf}));
        if (!got)
            return std::unexpected(got.error());
        out.append(buf, got->size());
        if (got->empty())
            break;
    }
    return out;
}

[[nodiscard]] bool consults_db(QuirkId quirk) noexcept {
    return quirk != QuirkId::TouchGun;
}

[[nodiscard]] WireWords dial_map_for(const JoyPlan& joy) noexcept {
    WireWords map{};
    map[joy.paddle_idx.value_or(kJoyBitBtn1)] = PackedKeys::lone(kDialButton);
    return map;
}

}

InputEnumerator InputEnumerator::create(const Vfs& storage, std::string_view input_dir) {
    return InputEnumerator(storage, input_dir);
}

DeviceTable InputEnumerator::take_table() noexcept {
    DeviceTable out = std::move(table_);
    table_ = DeviceTable{};
    return out;
}

Ex<void> InputEnumerator::enumerate() {

    table_ = DeviceTable{};
    stats_.overflow = {};
    stats_.empty_id_skips = {};
    stats_.mouse_fixups = {};

    stats_.rejected = {};
    stats_.devices = {};

    auto walk = os::DirWalk::open(input_dir_.c_str());
    if (!walk)
        return std::unexpected(walk.error());

    unsigned seen = 0;
    for (auto entry = walk->next(); entry && *entry; entry = walk->next()) {
        const std::string_view name = (*entry)->name;
        if (!name.starts_with("event") && !name.starts_with("mouse"))
            continue;
        ++seen;
        if (table_.full()) {

            stats_.overflow.add();
            continue;
        }
        std::string path(input_dir_);
        path.push_back('/');
        path.append(name);
        auto dev = InputDevice::open(path);
        if (!dev)
            continue;
        (void)admit_and_adopt(std::move(*dev));
    }

    if (auto r = resolve_identities(); !r)
        return r;

    if (stats_.overflow != infra::Tally{}) {
        return std::unexpected(Error{Errc::slot_range, ERR_SITE(), seen});
    }
    return {};
}

bool InputEnumerator::admit_and_adopt(InputDevice&& dev) {
    const NodeFacts node = NodeFacts::of(dev.facts());
    const Admission adm = admit_node(node);
    if (!adm.accept) {
        stats_.rejected.add();
        return false;
    }
    QuirkId quirk = adm.quirk;
    if (quirk == QuirkId::None) {
        if (const std::optional<QuirkId> gun = classify_gun(node))
            quirk = *gun;
        else if (const std::optional<QuirkId> role = classify_role(roles_, node))
            quirk = *role;
    }
    dev.set_quirk(quirk);
    if (!table_.add(std::move(dev))) {
        stats_.overflow.add();
        return false;
    }
    return true;
}

Ex<void> InputEnumerator::resolve_identities() {

    std::vector<InputDevice>& devices = table_.devices;
    std::vector<DeviceFacts*> slots;
    slots.reserve(devices.size());
    for (InputDevice& d : devices) {

        rules::derive_idstr(d.facts());
        slots.push_back(&d.facts());
    }

    std::string proc;
    if (auto text = read_all(kProcDevices); text) {
        proc = std::move(*text);
    }

    const rules::MergeStats st = rules::resolve_identities(slots, proc, cfg_no_merge_, spinner_);
    const rules::UniquePolicy unique{false, false, unique_rows_};
    stats_.mouse_fixups = st.mouse_fixups;
    stats_.empty_id_skips = st.empty_id_skips;
    joycons_.join(slots);

    for (InputDevice& d : devices) {
        d.identity().unique_filenames = rules::wants_unique_mapping(d.identity(), unique);
    }
    stats_.devices.set(infra::Tally{static_cast<unsigned>(devices.size())});
    apply_deadzones();
    return {};
}

void InputEnumerator::apply_deadzones() noexcept {
    for (InputDevice& d : table_.devices) {
        d.set_deadzone(rules::deadzone_for(d.facts(), cfg_deadzone_));
        d.set_dpad_threshold(cfg_dpad_threshold_);
    }
}

void InputEnumerator::install_maps_(
    InputDevice& d,
    std::string_view core,
    const JoyPlan& joy,
    CoreNames names
) {

    SysWords sys = rules::default_sys_map();
    MapOrigin origin = MapOrigin::Default;
    if (auto m = maps_.load_joy_words(std::string_view{}, d.identity(), d.mod()); m) {
        sys = as_sys_words(*m);
        origin = MapOrigin::File;
    } else if (
        std::optional<DbMap> db = consults_db(d.quirk()) ? db_.lookup(d, names) : std::nullopt
    ) {
        sys = db->map;
        origin = db->origin;
    }
    d.install_sys_map(sys);
    d.set_map_origin(origin);

    if (core.empty()) {
        d.install_joy_map(as_wire_words(sys));
        return;
    }

    if (auto m = maps_.load_joy_words(core, d.identity(), d.mod()); m) {
        d.install_joy_map(*m);
        return;
    }

    d.install_joy_map(rules::derive_joy_map(d.sys_map(), joy.stick_dpad, joy));
}

Ex<void> InputEnumerator::load_maps_for(
    CoreSlug core_in,
    bool front_end,
    infra::OptRef<const IAnalogReshape> reshape,
    const JoyPlan& joy,
    StickReach reach,
    CoreNames names
) {

    const std::string_view core = front_end ? std::string_view{} : core_in.view();

    const WireWords dial_map = dial_map_for(joy);

    infra::Tally mapped{};
    for (InputDevice& d : table_.devices) {
        if (quirk_traits(d.quirk()).pdsp) {

            d.install_sys_map(SysWords{});
            d.set_map_origin(MapOrigin::Default);
            d.install_joy_map(dial_map);
        } else {
            install_maps_(d, core, joy, names);
        }

        d.set_reshape(reshape);
        d.set_stick_reach(reach);
        if (d.has_nonzero_joy_map())
            mapped.add();
        bind_engines_(d, core);
    }
    table_.mapped.set(mapped);
    table_.basis = MapBasis::of(core_in.view(), front_end, joy, names.conf);
    reshape_ = reshape;
    joy_plan_ = joy;
    return {};
}

void InputEnumerator::set_cfg_deadzone_rules(
    std::span<const DeadzoneRule> rows,
    DpadThreshold edge
) {
    cfg_deadzone_.assign(rows.begin(), rows.end());
    cfg_dpad_threshold_ = edge;
    apply_deadzones();
}

void InputEnumerator::set_cfg_no_merge_rules(std::span<const NoMergeRule> rows) {
    cfg_no_merge_.assign(rows.begin(), rows.end());
}

void InputEnumerator::set_spinner(SpinnerPolicy spinner) noexcept {
    spinner_ = spinner;
}

void InputEnumerator::bind_engines_(InputDevice& d, std::string_view core) {
    DeviceEngines& e = d.engines();
    const VidPidKey key = d.identity().key();
    e.role = bind_role(roles_, key, d.quirk());
    if (const std::optional<JoyConSide> side = joycon_side(d.quirk())) {
        const bool joined = d.facts().joycon_mate.has_value();
        e.joycon.emplace(*side, joined ? JoyConHold::Joined : JoyConHold::Alone);
        if (joined && *side == JoyConSide::Left)
            d.declare_hat();
    }

    const bool joystick = e.role.kind == RoleKind::KeyboardJoystick;
    e.keys
        .bind(keyboard_, d.facts(), joystick ? std::nullopt : load_key_remap(maps_, d.identity()));

    e.advanced.bind(load_advanced_map(maps_, core, d.identity(), d.mod()), d.joy_map());
    const std::optional<GunCal> defaults = GunCal::defaults_for(d.quirk(), key);
    const std::optional<GunCal> cal = defaults ? load_gun_cal(maps_, core, d.identity())
                                               : std::nullopt;
    e.gun.bind(d.quirk(), cal ? cal : defaults);
    if (e.role.kind == RoleKind::Wheel) {
        e.role.wheel = wheel_axes_of(NodeFacts::of(d.facts())).value_or(WheelAxes{});
        apply_wheel_setup(d, roles_);
    }
}

void InputEnumerator::set_unique_mapping(std::span<const VidPidKey> rows) {
    unique_rows_.assign(rows.begin(), rows.end());
}

}
