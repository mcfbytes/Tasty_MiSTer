// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/input/force_channel.h"

#include <cstdint>

namespace mister::svc::input {

namespace {

constexpr std::uint16_t kPushesRight = 0xC000;
constexpr std::uint16_t kVibrationPeriodMs = 50;

void fill_condition(ff_effect& e, ForceKind kind, os::FfStrength strength) noexcept {
    const os::FfStrength slope = kind == ForceKind::Spring ? os::FfStrength::kFull : strength;
    for (ff_condition_effect& c : e.u.condition) {
        c = ff_condition_effect{};
        c.right_coeff = slope.to_kernel();
        c.left_coeff = slope.to_kernel();
        os::FfLevel::twice(strength).saturate(c);
    }
}

[[nodiscard]] ff_effect effect_of(
    ForceKind kind,
    os::FfStrength strength,
    os::FfEffectId id
) noexcept {
    ff_effect e{};
    id.stamp_into(e);
    e.direction = kPushesRight;
    switch (kind) {
        case ForceKind::Constant:
            e.type = FF_CONSTANT;
            e.u.constant.level = strength.to_kernel();
            break;
        case ForceKind::Vibration:
            e.type = FF_PERIODIC;
            e.u.periodic.waveform = FF_SINE;
            e.u.periodic.period = kVibrationPeriodMs;
            e.u.periodic.magnitude = strength.to_kernel();
            break;
        case ForceKind::Spring:
            e.type = FF_SPRING;
            fill_condition(e, kind, strength);
            break;
        case ForceKind::Damper:
            e.type = FF_DAMPER;
            fill_condition(e, kind, strength);
            break;
        case ForceKind::Friction:
            e.type = FF_FRICTION;
            fill_condition(e, kind, strength);
            break;
        case ForceKind::kCount:
            break;
    }
    return e;
}

}

ForceChannel ForceChannel::probe(const os::Evdev& ev) noexcept {
    if (!ev.effect_count() || !ev.has_ff(FF_CONSTANT))
        return ForceChannel{};
    Capabilities c{
        .kinds = ForceKinds::of({ForceKind::Constant}),
        .autocentre = ev.has_ff(FF_AUTOCENTER)
    };
    if (ev.has_ff(FF_SPRING))
        c.kinds.insert(ForceKind::Spring);
    if (ev.has_ff(FF_DAMPER))
        c.kinds.insert(ForceKind::Damper);
    if (ev.has_ff(FF_FRICTION))
        c.kinds.insert(ForceKind::Friction);
    if (ev.has_ff(FF_PERIODIC) && ev.has_ff(FF_SINE))
        c.kinds.insert(ForceKind::Vibration);
    return ForceChannel{c};
}

void ForceChannel::set_(IWheelMotor& motor, ForceKind kind, os::FfStrength strength) noexcept {
    Slot& s = slot_(kind);
    if (!kinds_.contains(kind) || strength == s.shown)
        return;
    if (strength.none()) {
        s.shown = strength;
        if (s.id && s.playing)
            motor.play(*s.id, false);
        s.playing = false;
        return;
    }
    const auto id = motor.upload(effect_of(kind, strength, s.id.value_or(os::FfEffectId{})));
    if (!id) {

        if (!s.id)
            kinds_.remove(kind);
        return;
    }
    s.id = *id;
    s.shown = strength;
    if (!s.playing)
        motor.play(*id, true);
    s.playing = true;
}

void ForceChannel::host_centre_(IWheelMotor& motor, const HostCentring& host, bool on) noexcept {
    switch (host.kind) {
        case WheelCentring::Autocentre:
            motor.centre(on ? host.strength.ff_level() : os::FfLevel{});
            return;
        case WheelCentring::Spring:
            if (host.spring != os::FfEffectId{})
                motor.play(host.spring, on);
            return;
        case WheelCentring::None:
            return;
    }
}

void ForceChannel::drop_autocentre_(IWheelMotor& motor, const HostCentring& host) noexcept {
    if (spring_as_autocentre_ && host.kind != WheelCentring::Autocentre)
        motor.centre(os::FfLevel{});
    spring_as_autocentre_.reset();
}

void ForceChannel::drive(
    IWheelMotor& motor,
    const proto::user_io::WheelForces& f,
    const HostCentring& host
) noexcept {
    if (!capable_)
        return;
    if (!f.active)
        return release(motor, host);
    driven_ = true;
    if (f.centres != core_centres_) {
        host_centre_(motor, host, !f.centres);
        if (!f.centres) {
            set_(motor, ForceKind::Spring, os::FfStrength{});
            drop_autocentre_(motor, host);
        }
        core_centres_ = f.centres;
    }
    set_(motor, ForceKind::Constant, host.strength.share_of(f.constant));
    if (f.centres) {
        const os::FfStrength spring = host.strength.share_of(f.spring);
        if (kinds_.contains(ForceKind::Spring)) {
            set_(motor, ForceKind::Spring, spring);
        } else if (autocentre_ && spring_as_autocentre_ != spring) {
            spring_as_autocentre_ = spring;
            motor.centre(os::FfLevel::twice(spring));
        }
    }
    set_(motor, ForceKind::Damper, host.strength.share_of(f.damper));
    set_(motor, ForceKind::Friction, host.strength.share_of(f.friction));
    set_(motor, ForceKind::Vibration, host.strength.share_of(f.vibration));
}

void ForceChannel::release(IWheelMotor& motor, const HostCentring& host) noexcept {
    if (!driven_)
        return;
    for (Slot& s : slots_) {
        if (s.id)
            motor.erase(*s.id);
        s = Slot{};
    }
    drop_autocentre_(motor, host);
    if (core_centres_)
        host_centre_(motor, host, true);
    core_centres_ = false;
    driven_ = false;
}

}
