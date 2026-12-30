// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/input/input_device.h"
#include "svc/input/analog_reshape.h"

#include <algorithm>
#include <array>
#include <bitset>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cmath>
#include <span>
#include <utility>

#include "infra/byte_count.h"
#include "infra/error.h"
#include "infra/indexed_array.h"
#include "infra/prelude.h"
#include "infra/saturating.h"
#include "infra/tally.h"
#include "proto/paddle_pos.h"
#include "proto/spinner_travel.h"
#include "input_rules.h"
#include "os/file_create.h"
#include "svc/input/device_roles.h"
#include "svc/input/evdev_wheel_motor.h"
#include "svc/input/jamma_panel.h"
#include "svc/input/sys_button.h"

namespace mister::svc::input {

namespace {

const AxisCal kNullAxis{};

}

namespace {

AxisSlots cache_slots(const os::Evdev& ev) {
    AxisSlots slots{};
    for (unsigned code = 0; code < kAxisCount; ++code) {
        const std::optional<input_absinfo> info = ev.abs_info(code);
        if (!info)
            continue;
        slots[AxisPosition{code}].cal = AxisCal{
            .min = AbsValue{info->minimum},
            .max = AbsValue{info->maximum},
            .flat = AbsValue{info->flat},
            .fuzz = AbsValue{info->fuzz}
        };
    }
    return slots;
}

OsdCombo::Claim claim_of(
    SysButton word,
    const SysWords& sys,
    EvdevCode code,
    bool pressed
) noexcept {
    return OsdCombo::Claim{sys[word] == PackedKeys::lone(code), pressed};
}

struct LightCode {
    LockLed led;
    unsigned code;
};

constexpr std::array kLightCodes{
    LightCode{LockLed::Scroll, LED_SCROLLL},
    LightCode{LockLed::Num, LED_NUML},
    LightCode{LockLed::Caps, LED_CAPSL}
};

}

Ex<InputDevice> InputDevice::open(std::string_view devnode) {
    if (devnode.empty()) {
        return std::unexpected(Error{Errc::not_found, ERR_SITE(), 0});
    }
    std::string path(devnode);

    constexpr os::OpenFlags kOpenFlags = os::OpenFlags::read_write().nonblocking();
    auto opened = os::open_existing(path.c_str(), kOpenFlags);
    if (!opened)
        return std::unexpected(opened.error().refusal(Errc::os, ERR_SITE()));
    os::Evdev ev = os::Evdev::adopt(std::move(*opened));

    InputDevice dev;
    dev.facts_.devname = path;
    dev.facts_.mouse = rules::is_mouse_node(path);
    if (!dev.facts_.mouse) {
        if (const auto id = ev.id()) {
            dev.facts_.id.vid = Vid{id->vendor};
            dev.facts_.id.pid = Pid{id->product};
            dev.facts_.id.version = id->version;
            dev.facts_.id.bustype = id->bustype;
        }
        char name[128] = {};
        if (const auto got = ev.name(name))
            dev.facts_.id.name = *got;

        char uniq[32] = {};
        if (const auto got = ev.uniq(uniq))
            dev.facts_.uniq = *got;
        dev.facts_.accelerometer = ev.has_prop(INPUT_PROP_ACCELEROMETER);
        dev.axes_ = cache_slots(ev);
        dev.key_bits_ = ev.key_codes();
        dev.abs_bits_ = ev.abs_codes();
        dev.rumble_ = RumbleChannel::probe(ev);
        dev.force_ = ForceChannel::probe(ev);
        dev.has_lights_ = std::ranges::any_of(kLightCodes, [&ev](const LightCode& l) {
            return ev.has_led(l.code);
        });
    }
    dev.ev_ = std::move(ev);

    if (dev.facts_.mouse)
        (void)dev.promote_imps();
    return dev;
}

InputDevice::ImpsPromotion InputDevice::promote_imps() noexcept {
    static constexpr std::array kSeq{
        std::byte{0xf3},
        std::byte{200},
        std::byte{0xf3},
        std::byte{100},
        std::byte{0xf3},
        std::byte{80}
    };
    constexpr std::byte kAck{0xFA};
    const Ex<infra::ByteCount> wrote = ev_.write_bytes(kSeq);
    if (!wrote || !wrote->covers(std::span<const std::byte>{kSeq})) {
        std::fprintf(stderr, "Cannot switch %s to ImPS/2 protocol(1)\n", facts_.devname.c_str());
        return ImpsPromotion::WriteRefused;
    }
    std::array<std::byte, 4> answer{};
    const Ex<infra::ByteCount> got = ev_.read_bytes(answer);
    if (!got || *got != infra::ByteCount{1} || answer.front() != kAck) {
        std::fprintf(stderr, "Failed to switch %s to ImPS/2 protocol(2)\n", facts_.devname.c_str());
        return ImpsPromotion::NoAck;
    }
    return ImpsPromotion::Promoted;
}

const AxisCal& InputDevice::axis(EvdevCode code) const {
    const auto slot = AxisPosition::of<kAxisCount>(code);
    if (!slot)
        return kNullAxis;
    return axes_[*slot].cal;
}

Ex<void> InputDevice::hold_spring(const ff_effect& spring) noexcept {
    ff_effect replacing = spring;
    spring_.stamp_into(replacing);
    const Ex<os::FfEffectId> id = ev_.upload_effect(replacing);
    if (!id)
        return std::unexpected(id.error());
    const bool first = spring_ == os::FfEffectId{};
    spring_ = *id;
    if (!first)
        return {};
    return ev_.play(*id);
}

const SysWords& DeviceMaps::install_sys(const SysWords& words) noexcept {
    sys = words;
    if (packed_word(sys[kSysBtnCntEsc]) == 0)
        sys[kSysBtnCntEsc] = sys[kSysBtnCntOk];
    return sys;
}

std::span<const PackedKeys> DeviceMaps::wire_view() const noexcept {
    static constexpr WireWords kUnset{};
    return wire ? std::span<const PackedKeys>{*wire} : std::span<const PackedKeys>{kUnset};
}

void InputDevice::install_sys_map(const SysWords& words) noexcept {

    SysWords own = words;
    if (quirk_traits(facts_.quirk).wheel) {
        for (const SysButton axis : kSysAxisCluster)
            own[axis] = PackedKeys{};
        own[kSysBtnAxisX] = PackedKeys{};
        own[kSysBtnAxisY] = PackedKeys{};
    }
    const SysWords& fixed = maps_.install_sys(own);
    stick_route_ = StickRoute::of(fixed);

    maps_.set_menu(rules::derive_menu_map(fixed, quirk_traits(facts_.quirk).menu_axis_keys));
}

JoyMask InputDevice::menu_buttons_of(const HeldKeys& down) const noexcept {

    const std::optional<JammaPanel> panel = JammaPanel::of(engines_.role);
    return rules::mask_for(maps_.menu, panel ? panel->read(down) : down);
}

bool InputDevice::matches_sys_button(EvdevCode code) const noexcept {
    if (code.is_unset())
        return false;
    for (SysButton word{}; is_pad_control(word); word = word.next()) {
        const PackedKeys packed = maps_.sys[word];
        if (packed == PackedKeys{})
            continue;
        if (packed.lo == code || packed.hi == code)
            return true;
    }
    return false;
}

JoyMask InputDevice::osd_combo_buttons() const noexcept {
    const auto is_combo_code = [this](EvdevCode code) {
        return !code.is_unset()
            && (claim_of(kSysBtnCntOk, maps_.sys, code, true).named
                || claim_of(kSysBtnCntEsc, maps_.sys, code, true).named);
    };
    JoyMask out{};
    JoyBit bit{};
    for (const PackedKeys w : maps_.wire_view()) {
        if (is_combo_code(w.lo) || is_combo_code(w.hi))
            out = out.with(bit.mask());
        bit = bit.next();
    }
    return out;
}

bool InputDevice::has_nonzero_joy_map() const noexcept {
    if (!maps_.wire_present())
        return false;
    for (const PackedKeys w : *maps_.wire) {
        if (w != PackedKeys{})
            return true;
    }
    return false;
}

Ex<void> InputDevice::set_grabbed(bool on) {
    if (!ev_.valid())
        return std::unexpected(Error{Errc::not_found, ERR_SITE(), 0});
    const Ex<void> grabbed = ev_.grab(on);
    if (!grabbed)
        return grabbed;
    grabbed_ = on;
    return {};
}

void InputDevice::show_lights(LockLeds level) noexcept {
    if (!has_lights_)
        return;
    for (const LightCode& l : kLightCodes)
        (void)ev_.set_led(l.code, level.contains(l.led));
}

HostCentring InputDevice::host_centring_(WheelForce strength) const noexcept {
    return HostCentring{
        .kind = wheel_centring_of(facts_.id.key()),
        .spring = spring_,
        .strength = strength
    };
}

void InputDevice::drive_wheel(
    const proto::user_io::WheelForces& forces,
    WheelForce strength
) noexcept {
    centred_at_ = strength;
    EvdevWheelMotor motor{ev_};
    force_.drive(motor, forces, host_centring_(strength));
}

void InputDevice::release_wheel(WheelForce strength) noexcept {
    EvdevWheelMotor motor{ev_};
    force_.release(motor, host_centring_(strength));
}

bool InputDevice::release_for_handover() noexcept {
    release_wheel(centred_at_);
    bool ok = rumble_.release(ev_);
    if (grabbed_) {
        ok = ev_.valid() && ev_.grab(false).has_value() && ok;
        grabbed_ = false;
    }
    return ok;
}

void InputDevice::seed_held_keys() noexcept {
    const std::bitset<KEY_CNT> held = ev_.held_codes();
    held_at_open_ = HeldKeys{};
    for (std::uint16_t code = 0; code < KEY_CNT; ++code)
        if (held.test(code))
            held_at_open_ = held_at_open_.with(EvdevCode{code});
}

void InputDevice::forget_held() noexcept {
    hold_ = KeyHold{};
    held_at_open_ = HeldKeys{};
}

void InputDevice::claim_presses() noexcept {
    const std::optional<JammaPanel> panel = JammaPanel::of(engines_.role);
    for (std::size_t i = 0; i < report_.keys.count(); ++i) {
        const KeyEvent e = report_.keys.at(i);
        if (!e.pressed)
            continue;
        if (panel)
            hold_.claim(panel->keys_of(e.code));
        else
            hold_.claim(e.code);
    }
}

bool InputDevice::withhold_claimed() noexcept {
    if (!hold_.withhold_claimed())
        return false;
    refold_();
    return true;
}

void InputDevice::resume_from(const InputDevice& before) noexcept {
    const bool rewritten = engines_.keys.rewrites() || before.engines_.keys.rewrites();
    hold_ = rewritten ? before.hold_.without(kKeyboardKeys) : before.hold_;
    osd_ = before.osd_;
    touchpad_ = before.touchpad_;
    for (std::size_t row = 0; row < kAxisCount; ++row)
        axes_[AxisPosition{row}].edge = before.axes_[AxisPosition{row}].edge;
    for (const StickIndex s : kSticks) {
        sticks_[s].resume_from(before.sticks_[s]);
        report_.stick[s] = sticks_[s].published;
    }

    if (facts_.quirk == before.facts_.quirk) {
        engines_.spinner = before.engines_.spinner;
        engines_.vcs = before.engines_.vcs;
        engines_.madcatz = before.engines_.madcatz;
    }
    if (engines_.joycon && before.engines_.joycon)
        engines_.joycon->resume_from(*before.engines_.joycon);
    refold_();
}

void InputDevice::declare_hat() noexcept {
    for (const EvdevCode axis : {EvdevCode{ABS_HAT0X}, EvdevCode{ABS_HAT0Y}}) {
        const auto pos = AxisPosition::of<kAxisCount>(axis);
        if (pos)
            axes_[*pos].cal = AxisCal{.min = AbsValue{-1}, .max = AbsValue{1}};
    }
}

void InputDevice::refold_() noexcept {
    if (maps_.wire_present())
        joy_prev_ = rules::mask_for(*maps_.wire, hold_.for_core());
    menu_prev_ = menu_buttons_of(hold_.down());
    report_.buttons = joy_prev_;
    report_.menu_buttons = menu_prev_;
    engines_.advanced.rebase(joy_prev_);
}

void InputDevice::mark_down(EvdevCode code, bool on) noexcept {
    if (on)
        hold_.press(code);
    else
        hold_.release(code);
}

void InputDevice::push_key_edge(EvdevCode code, bool pressed) noexcept {
    push_key_edge(HeldAs{code}, code, pressed);
}

void InputDevice::push_key_edge(HeldAs held, EvdevCode code, bool pressed) noexcept {
    mark_down(held.key, pressed);
    keys_changed_ = true;
    report_.keys.push(KeyEvent{code, pressed});
}

void InputDevice::track_osd_combo(EvdevCode code, bool pressed) noexcept {
    if (code.is_unset())
        return;
    const OsdCombo::Claims claims{
        .escape = claim_of(kSysBtnCntEsc, maps_.sys, code, pressed),
        .ok = claim_of(kSysBtnCntOk, maps_.sys, code, pressed)
    };
    const OsdCombo::Turn turn = osd_.update(claims);

    if (code.is_key())
        return;
    if (turn == OsdCombo::Turn::made) {
        if (report_.osd_makes != 0xFFu)
            ++report_.osd_makes;
    } else if (turn == OsdCombo::Turn::broken) {
        if (report_.osd_breaks != 0xFFu)
            ++report_.osd_breaks;
    }
}

void InputDevice::synth_axis(AxisPosition slot, EvdevCode code, AbsValue value) noexcept {

    if (quirk_traits(facts_.quirk).pdsp)
        return;
    AxisSlot& state = axes_[slot];
    const AxisCal& cal = state.cal;

    AxisSlot::Edge edge = AxisSlot::Edge::none;
    if (cal.hat()) {

        if (value == cal.min)
            edge = AxisSlot::Edge::low;
        if (value == cal.max)
            edge = AxisSlot::Edge::high;
    } else {

        bool only_max = true;
        for (const SysButton axis : kSysAxisCluster) {
            const PackedKeys w = maps_.sys[axis];
            if (w != PackedKeys{} && w.lo == code)
                only_max = false;
        }
        if (value.below_centre_of(cal, dpad_threshold_) && !only_max)
            edge = AxisSlot::Edge::low;
        if (value.above_centre_of(cal, dpad_threshold_))
            edge = AxisSlot::Edge::high;
    }

    const AxisSlot::Edge last = state.edge;
    if (last == edge)
        return;
    state.edge = edge;
    if (last != AxisSlot::Edge::none) {
        push_key_edge(AxisSlot::code_of(last, code), false);
        if (report_.axis_edges != 0xFFFFu)
            ++report_.axis_edges;
    }
    if (edge != AxisSlot::Edge::none) {
        push_key_edge(AxisSlot::code_of(edge, code), true);
        if (report_.axis_edges != 0xFFFFu)
            ++report_.axis_edges;
    }
}

namespace {

struct PersonalityFilter {
    QuirkTraits traits{};
    bool touchpad_aims = false;

    static constexpr EvdevCode kLastDsAxis{40};

    [[nodiscard]] bool drops(const input_event& ev) const noexcept {

        if (traits.touchpad
            && ev.type == EV_KEY
            && (ev.code == BTN_TOOL_FINGER
                || ev.code == BTN_TOUCH
                || ev.code == BTN_TOOL_DOUBLETAP)) {
            return true;
        }
        if (ev.type != EV_ABS || !traits.dualshock_axes)
            return false;

        const EvdevCode code{ev.code};
        if (code > kLastDsAxis)
            return true;

        return traits.touchpad
            && !touchpad_aims
            && (code == EvdevCode{ABS_X} || code == EvdevCode{ABS_Y});
    }
};

std::int32_t reach_range(StickReach reach) {
    return reach == StickReach::LowByte ? AnalogXy::kAxisLowByte : AnalogXy::kAxisMax;
}

std::int32_t normalize_axis(AbsValue value, const AxisCal& cal, StickReach reach) {
    const std::int32_t range = reach_range(reach);
    std::int32_t v = value.recentred_in(cal, range);
    if (v < -range)
        v = -range;
    else if (v > AnalogXy::kAxisMax)
        v = AnalogXy::kAxisMax;
    return v;
}

constexpr Deadzone kStickJitter{1};

constexpr StickAxis kSteering{kLeftStick, AnalogXy::Axis::X};
constexpr StickAxis kAccelerator{kLeftStick, AnalogXy::Axis::Y};
constexpr StickAxis kBrake{kRightStick, AnalogXy::Axis::Y};
constexpr StickAxis kClutch{kRightStick, AnalogXy::Axis::X};

}

EvdevCode InputDevice::named_key_(EvdevCode raw, bool pressed) noexcept {
    if (facts_.quirk != QuirkId::AtariVcs)
        return raw;
    engines_.vcs.note_key(raw, pressed);
    return VcsStick::button_of(raw);
}

void InputDevice::decode_key(const input_event& ev) noexcept {
    const bool pressed = ev.value != 0;
    const EvdevCode raw{ev.code};
    if (facts_.quirk == QuirkId::MadCatz360 && engines_.madcatz.takes_key(raw, pressed))
        return;
    if (engines_.joycon) {
        engines_.joycon->note_key(raw, pressed);
        if (const auto hat = engines_.joycon->take_direction(raw, pressed)) {
            const auto at = AxisPosition::of<kAxisCount>(hat->axis);
            if (at)
                synth_axis(*at, hat->axis, hat->value);
            return;
        }
    }
    const EvdevCode key = engines_.keys.translate(named_key_(raw, pressed), pressed);
    const std::optional<JammaPanel> panel = JammaPanel::of(engines_.role);
    const EvdevCode code = panel ? panel->read(key) : key;
    engines_.gun.note_key(code, pressed);
    track_osd_combo(code, pressed);
    push_key_edge(HeldAs{key}, code, pressed);
    if (engines_.keys.menu_tapped()) {

        push_key_edge(EvdevCode{KEY_MENU}, true);
        push_key_edge(EvdevCode{KEY_MENU}, false);
    }
    if (ev.code >= BTN_LEFT && ev.code <= BTN_MIDDLE) {
        const proto::MouseButtons bit = proto::MouseButtons::nth(ev.code - BTN_LEFT);
        report_.mouse_buttons = pressed ? report_.mouse_buttons.with(bit)
                                        : report_.mouse_buttons.without(bit);
        report_.mouse_changed = true;
    }
}

void InputDevice::decode_rel(const input_event& ev) noexcept {

    if (ev.code == REL_DIAL) {
        report_.dials = report_.dials.with_spin(proto::SpinnerTravel{ev.value});
        return;
    }
    if (ev.code == REL_X)
        report_.motion.dx += ev.value;
    else if (ev.code == REL_Y)
        report_.motion.dy += ev.value;
    else if (ev.code == REL_WHEEL)
        report_.motion.wheel -= ev.value;
    else
        return;
    report_.mouse_changed = true;
}

bool InputDevice::takes_dial_axis_(EvdevCode code, AbsValue value) noexcept {
    if (facts_.quirk == QuirkId::AtariVcs && code == EvdevCode{ABS_RUDDER}) {
        report_.dials = report_.dials.folded(engines_.vcs.turn(value));
        return true;
    }
    if (facts_.quirk == QuirkId::MadCatz360
        && code == EvdevCode{ABS_HAT0X}
        && engines_.madcatz.takes_hat()) {
        report_.dials = report_.dials.folded(engines_.madcatz.hat(value));

        if (const auto pos = AxisPosition::of<kAxisCount>(code))
            synth_axis(*pos, code, AbsValue{});
        return true;
    }
    return false;
}

void InputDevice::note_paddle_(const AxisCal& declared, AbsValue value) noexcept {
    const auto range = declared.paddle_range();
    report_.dials = range ? report_.dials.with_paddle(proto::PaddlePos::scaled(value.v, *range))
                          : report_.dials.with_range_fault();
}

std::optional<StickAxis> InputDevice::stick_axis_(EvdevCode code) const noexcept {
    if (engines_.gun.is_gun()) {
        if (code == EvdevCode{ABS_X})
            return StickAxis{kLeftStick, AnalogXy::Axis::X};
        if (code == EvdevCode{ABS_Y})
            return StickAxis{kLeftStick, AnalogXy::Axis::Y};
    }
    return stick_route_.of_code(code);
}

bool InputDevice::takes_touchpad_axis_(EvdevCode code, AbsValue value) noexcept {
    if (!touchpad_.brief.on || !of_touchpad_pad())
        return false;
    const bool x = code == EvdevCode{ABS_X};
    if (!x && code != EvdevCode{ABS_Y})
        return false;
    if (facts_.quirk != QuirkId::Ds4Touch)
        return true;
    const AnalogXy::Axis axis = x ? AnalogXy::Axis::X : AnalogXy::Axis::Y;
    const AxisCal cal = TouchpadGun::range_of(axis);
    move_stick_(StickAxis{kLeftStick, axis}, normalize_axis(value, cal, reach_), cal, std::nullopt);
    return true;
}

void InputDevice::turn_wheel_(
    EvdevCode code,
    AbsValue value,
    const AxisCal& cal,
    std::optional<AxisPosition> pos
) noexcept {
    const WheelAxes& wheel = engines_.role.wheel;
    const std::int32_t swing = normalize_axis(value, cal, reach_);
    if (code == wheel.steer)
        return move_stick_(kSteering, swing, cal, pos);
    const std::int32_t pedal = wheel.rest == PedalRest::AtMin ? cal.pedal_at_bottom(value)
                                                              : cal.pedal_at_top(value);
    if (wheel.accel == code)
        return move_stick_(kAccelerator, pedal, cal, pos);
    if (wheel.brake == code)
        return move_stick_(kBrake, pedal, cal, pos);
    if (wheel.clutch == code)
        return move_stick_(kClutch, pedal, cal, pos);
    if (wheel.combo != code)
        return;
    const bool centred = kStickJitter.swallows(swing < 0 ? -swing : swing);
    move_stick_(kAccelerator, !centred && swing < 0 ? swing : 0, cal, pos);
    move_stick_(kBrake, !centred && swing > 0 ? -swing : 0, cal, pos);
}

void InputDevice::decode_abs(const input_event& ev) noexcept {
    const EvdevCode code{ev.code};
    const AbsValue sent{ev.value};
    const AbsValue value = engines_.joycon ? engines_.joycon->oriented(code, sent) : sent;
    if (takes_dial_axis_(code, value) || takes_touchpad_axis_(code, value))
        return;
    const auto pos = AxisPosition::of<kAxisCount>(code);

    const AxisCal& declared = pos ? axes_[*pos].cal : kNullAxis;
    const AxisCal cal = engines_.gun.cal_for(code, declared);
    const GunPoint before = engines_.gun.aim();
    engines_.gun.note_raw(code, value, declared);
    if (engines_.gun.aim() != before)
        report_.gun_aimed = true;

    if (const auto camera = engines_.gun.camera_axis(code, value, declared)) {
        if (camera->aims)
            move_stick_(
                StickAxis{kLeftStick, *camera->aims},
                normalize_axis(camera->value, cal, reach_),
                cal,
                pos
            );
        return;
    }
    if (quirk_traits(facts_.quirk).wheel) {

        if (declared.spans())
            turn_wheel_(code, value, cal, pos);
        if (pos)
            synth_axis(*pos, code, value);
        return;
    }
    const std::optional<StickAxis> at = stick_axis_(code);
    if (!at) {
        if (code == EvdevCode{ABS_WHEEL})
            note_paddle_(declared, value);
        if (pos)
            synth_axis(*pos, code, value);
        return;
    }

    const std::int32_t norm = normalize_axis(value, cal, reach_);
    const bool jitter = kStickJitter.swallows(norm < 0 ? -norm : norm);
    const std::int32_t v = jitter && quirk_traits(facts_.quirk).stick_arm ? 0 : norm;
    move_stick_(*at, v, cal, pos);

    if (pos)
        synth_axis(*pos, code, value);
}

void InputDevice::move_stick_(
    StickAxis at,
    std::int32_t v,
    const AxisCal& cal,
    std::optional<AxisPosition> pos
) noexcept {
    const auto [stick, axis] = at;
    StickState& st = sticks_[stick];
    st.raw = axis == AnalogXy::Axis::X ? AnalogXy{v, st.raw.y} : AnalogXy{st.raw.x, v};

    st.learn(rules::is_diagonal(st.raw));
    if (pos) {
        const auto seen = static_cast<std::int32_t>(magnitude(st.raw, axis));
        AxisCal& cached = axes_[*pos].cal;
        if (seen > cached.seen_max)
            cached.seen_max = seen;
    }

    const StickCal sc = st.cal();

    AnalogXy xy = rules::apply_deadzone(
        st.raw,
        rules::DeadzoneParams{deadzone_, sc, -reach_range(reach_)}
    );

    if (reshape_)
        xy = reshape_->reshape(xy, cal, sc);
    if (!(xy == st.published)) {
        report_.stick_changed[stick] = true;
        st.published = xy;
    }
    report_.stick[stick] = xy;
}

void InputDevice::decode_mousedev(const MousedevPacket& packet) noexcept {
    const QuirkId quirk = facts_.quirk;
    if (quirk == QuirkId::TouchGun)
        return;
    if (touchpad_.brief.on && of_touchpad_pad()) {

        report_.mouse_changed = report_.mouse_buttons != proto::MouseButtons{};
        report_.mouse_buttons = proto::MouseButtons{};
        return;
    }
    const MouseMotion m = packet.motion;
    report_.motion.dx += m.dx;
    report_.motion.dy += m.dy;
    report_.motion.wheel += m.wheel;
    if (quirk == QuirkId::Mssp) {
        if (const auto down = engines_.spinner.button_edge(packet.buttons))
            push_key_edge(kDialButton, *down);
        report_.dials = report_.dials.folded(engines_.spinner.turn(m, facts_.spinner_prediv));
        return;
    }
    report_.mouse_buttons = packet.buttons;
    report_.mouse_changed = true;
}

namespace {

enum class ReadStop : std::uint8_t { Retry, Drained, Failed };

[[nodiscard]] ReadStop read_stop(const Error& why) noexcept {
    const auto err = static_cast<int>(why.detail);
    if (err == EINTR)
        return ReadStop::Retry;
    return err == EAGAIN || err == EWOULDBLOCK ? ReadStop::Drained : ReadStop::Failed;
}

}

Ex<infra::Tally> InputDevice::drain_mousedev() {
    constexpr unsigned kMaxReadsPerDrain = 64;
    infra::Tally decoded{};
    for (unsigned reads = 0; reads < kMaxReadsPerDrain; ++reads) {
        MousedevPacket::Bytes raw{};
        const Ex<infra::ByteCount> got = ev_.read_bytes(raw);
        if (!got) {
            const ReadStop stop = read_stop(got.error());
            if (stop == ReadStop::Retry)
                continue;
            if (stop == ReadStop::Drained)
                break;
            return std::unexpected(got.error());
        }
        const std::span<const std::byte> filled = got->first_in(std::span<const std::byte>{raw});
        if (filled.empty())
            break;
        if (!MousedevPacket::kPs2.fits_in(filled))
            report_.mouse_remainder = infra::sat_add(report_.mouse_remainder, filled.size());
        decoded.add();
        decode_mousedev(MousedevPacket::of(raw));
        if (filled.size() < raw.size())
            break;
    }
    mouse_buttons_ = report_.mouse_buttons;
    if (quirk_traits(facts_.quirk).pdsp)
        close_drain_();
    return decoded;
}

Ex<infra::Tally> InputDevice::drain() {
    if (!ev_.valid())
        return std::unexpected(Error{Errc::not_found, ERR_SITE(), 0});

    report_ = DeviceReport{};
    report_.buttons = joy_prev_;
    report_.menu_buttons = menu_prev_;
    report_.mouse_buttons = mouse_buttons_;

    for (const StickIndex i : kSticks)
        report_.stick[i] = sticks_[i].published;
    keys_changed_ = false;
    if (facts_.mouse)
        return drain_mousedev();
    infra::Tally decoded{};
    const PersonalityFilter filter{
        .traits = quirk_traits(facts_.quirk),
        .touchpad_aims = touchpad_.aims()
    };

    struct input_event evs[32];
    bool more = true;
    while (more) {
        const Ex<infra::ByteCount> got = ev_.read(evs);
        if (!got) {

            const ReadStop stop = read_stop(got.error());
            if (stop == ReadStop::Retry)
                continue;
            if (stop == ReadStop::Drained)
                break;
            return std::unexpected(got.error());
        }
        if (got->empty())
            break;
        const std::span<const struct input_event>
            whole = std::span<const struct input_event>{evs}.first(
                *got / infra::ByteCount{sizeof(struct input_event)}
            );
        if (whole.size() < std::size(evs))
            more = false;

        for (const struct input_event& ev : whole) {
            decoded.add();
            if (ev.type == EV_KEY)
                held_at_open_ = held_at_open_.without_or_unchanged(EvdevCode{ev.code});
            if (filter.traits.touchpad && ev.type == EV_ABS && ev.code == ABS_MT_TRACKING_ID)
                touchpad_.touched = ev.value >= 0;

            if (filter.drops(ev)) {
                if (report_.quirk_drops != 0xFFFFu)
                    ++report_.quirk_drops;
                continue;
            }
            switch (ev.type) {
                case EV_KEY:
                    decode_key(ev);
                    break;
                case EV_REL:
                    decode_rel(ev);
                    break;
                case EV_ABS:
                    decode_abs(ev);
                    break;
                default:
                    break;
            }
        }
    }

    mouse_buttons_ = report_.mouse_buttons;
    close_drain_();
    return decoded;
}

void InputDevice::close_drain_() noexcept {
    if (keys_changed_ && maps_.wire_present()) {

        const JoyMask now = rules::mask_for(*maps_.wire, hold_.for_core());
        report_.buttons = now;
        report_.buttons_changed = !(now == joy_prev_);
        joy_prev_ = now;
    }
    if (keys_changed_) {
        const JoyMask menu_now = menu_buttons_of(hold_.down());
        report_.menu_buttons = menu_now;
        menu_prev_ = menu_now;
    }
    report_.own_keys = report_.keys.count();
    engines_.advanced.evaluate(hold_.for_core(), report_);
}

}
