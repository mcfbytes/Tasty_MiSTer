// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <span>

#include "app/input/bt_idle_cell.h"
#include "infra/indexed_array.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "os/clock.h"
#include "svc/input/bt_idle_minutes.h"
#include "svc/input/device_table.h"
#include "svc/types.h"

namespace mister::svc::input {
class InputDevice;
}

namespace mister::app::input {

class BtIdleWatch {
    TASTY_SEAT_RESIDENT(Input);

public:
    BtIdleWatch(const os::IClock& clock, infra::OptRef<BtIdleCell> cell) noexcept
        : clock_(clock),
          cell_(cell) {}

    void set_after(svc::input::BtIdleMinutes after) noexcept;

    void note_key(const svc::input::InputDevice& d) noexcept;

    void rearm(svc::DeviceSlot slot, os::RawMonotonicClock::time_point at) noexcept;
    void clear(svc::DeviceSlot slot) noexcept;

    void serve(std::span<const svc::input::InputDevice> devices) noexcept;

private:
    [[nodiscard]] bool live_() const noexcept;
    void restart_() noexcept;

    struct Clock {
        os::RawMonotonicClock::time_point last_key{};
        bool keyed = false;
    };

    const os::IClock& clock_;
    infra::OptRef<BtIdleCell> cell_;
    svc::input::BtIdleMinutes after_{};
    infra::IndexedArray<Clock, svc::input::DeviceTable::kMaxDevices, svc::DeviceSlot> clocks_{};
    os::RawMonotonicClock::time_point next_check_{};
    bool keyed_ = false;
    BtIdleAsk ask_{};
};

}
