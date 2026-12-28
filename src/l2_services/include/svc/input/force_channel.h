// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <linux/input.h>

#include <array>
#include <cstdint>
#include <optional>

#include "infra/enum_set.h"
#include "infra/error.h"
#include "infra/message_sum.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "os/evdev.h"
#include "os/ff_effect_id.h"
#include "os/ff_level.h"
#include "os/ff_strength.h"
#include "proto/user_io/wheel_forces.h"
#include "svc/input/device_roles.h"
#include "svc/input/wheel_types.h"

namespace mister::svc::input {

enum class ForceKind : std::uint8_t { Constant, Spring, Damper, Friction, Vibration, kCount };
using ForceKinds = infra::EnumSet<ForceKind>;

class IWheelMotor {
public:
    [[nodiscard]] virtual Ex<os::FfEffectId> upload(const ff_effect& e) noexcept = 0;
    virtual void play(os::FfEffectId id, bool on) noexcept = 0;
    virtual void erase(os::FfEffectId id) noexcept = 0;
    virtual void centre(os::FfLevel level) noexcept = 0;

protected:
    IWheelMotor() = default;
    IWheelMotor(const IWheelMotor&) = default;
    IWheelMotor& operator=(const IWheelMotor&) = default;
    ~IWheelMotor() = default;
};

struct HostCentring {
    WheelCentring kind = WheelCentring::None;
    os::FfEffectId spring{};
    WheelForce strength{};
};

class ForceChannel {
    TASTY_SEAT_EXEMPT(component);

public:
    struct Capabilities {
        ForceKinds kinds{};
        bool autocentre = false;
    };

    constexpr ForceChannel() noexcept = default;

    explicit constexpr ForceChannel(Capabilities c) noexcept
        : kinds_(c.kinds),
          autocentre_(c.autocentre),
          capable_(c.kinds.contains(ForceKind::Constant)) {}

    [[nodiscard]] static ForceChannel probe(const os::Evdev& ev) noexcept;

    [[nodiscard]] constexpr bool capable() const noexcept { return capable_; }

    void drive(
        IWheelMotor& motor,
        const proto::user_io::WheelForces& f,
        const HostCentring& host
    ) noexcept;

    void release(IWheelMotor& motor, const HostCentring& host) noexcept;

private:
    struct Slot {
        std::optional<os::FfEffectId> id{};
        os::FfStrength shown{};
        bool playing = false;
    };

    [[nodiscard]] Slot& slot_(ForceKind k) noexcept { return slots_[infra::ordinal(k)]; }

    void set_(IWheelMotor& motor, ForceKind kind, os::FfStrength strength) noexcept;

    static void host_centre_(IWheelMotor& motor, const HostCentring& host, bool on) noexcept;

    void drop_autocentre_(IWheelMotor& motor, const HostCentring& host) noexcept;

    ForceKinds kinds_{};
    bool autocentre_ = false;
    bool capable_ = false;
    bool driven_ = false;
    bool core_centres_ = false;
    std::optional<os::FfStrength> spring_as_autocentre_{};
    std::array<Slot, infra::ordinal(ForceKind::kCount)> slots_{};
};

}
