// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <linux/input.h>

#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "os/evdev.h"
#include "os/ff_effect_id.h"
#include "os/ff_level.h"
#include "svc/input/force_channel.h"

namespace mister::svc::input {

class EvdevWheelMotor final : public IWheelMotor {
    TASTY_SEAT_EXEMPT(component);

public:
    explicit EvdevWheelMotor(const os::Evdev& ev) noexcept : ev_(ev) {}

    [[nodiscard]] Ex<os::FfEffectId> upload(const ff_effect& e) noexcept override {
        return ev_.upload_effect(e);
    }

    void play(os::FfEffectId id, bool on) noexcept override {
        (void)(on ? ev_.play(id) : ev_.stop(id));
    }

    void erase(os::FfEffectId id) noexcept override { (void)ev_.erase_effect(id); }

    void centre(os::FfLevel level) noexcept override { (void)ev_.set_autocentre(level); }

private:
    const os::Evdev& ev_;
};

}
