// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/input/bt_idle_watch.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "os/connect/bt_addr.h"
#include "svc/input/input_device.h"
#include "svc/input/input_rules_cell.h"
#include "svc/input/input_service.h"

namespace mister::app::input {

namespace {

constexpr std::chrono::seconds kCheckEvery{6};

}

BtIdleWatch::BtIdleWatch(
    const os::IClock& clock,
    svc::input::InputService& svc,
    infra::OptRef<BtIdleCell> cell
) noexcept
    : clock_(clock),
      svc_(svc),
      cell_(cell) {}

bool BtIdleWatch::live_() const noexcept {
    return cell_ && !after_.never();
}

void BtIdleWatch::set_after(svc::input::BtIdleMinutes after) noexcept {
    if (after == after_)
        return;
    after_ = after;
    restart_();
}

void BtIdleWatch::rearm(svc::DeviceSlot slot, os::RawMonotonicClock::time_point at) noexcept {
    clocks_[slot] = Clock{.last_key = at};
}

void BtIdleWatch::clear(svc::DeviceSlot slot) noexcept {
    clocks_[slot] = Clock{};
}

void BtIdleWatch::note_key(const svc::input::InputDevice& d) noexcept {
    if (!live_() || d.report().keys.empty())
        return;
    const std::optional<svc::DeviceSlot> owner = svc::DeviceSlot::at(d.facts().bind);
    if (!owner)
        return;
    clocks_[*owner].keyed = true;
    if (const auto mate = d.facts().joycon_mate)
        clocks_[*mate].keyed = true;
    keyed_ = true;
}

void BtIdleWatch::restart_() noexcept {
    const os::RawMonotonicClock::time_point now = clock_.now();
    for (Clock& c : clocks_)
        c = Clock{.last_key = now};
    keyed_ = false;
    next_check_ = now + kCheckEvery;
}

void BtIdleWatch::serve() noexcept {
    if (!live_())
        return;
    const os::RawMonotonicClock::time_point now = clock_.now();
    if (keyed_) {
        for (Clock& c : clocks_) {
            if (c.keyed)
                c = Clock{.last_key = now};
        }
        keyed_ = false;
    }
    if (now < next_check_)
        return;
    next_check_ = now + kCheckEvery;
    for (std::optional<os::connect::BtAddr>& a : ask_.addrs)
        a.reset();
    std::size_t asked = 0;
    std::size_t self = 0;
    for (const svc::input::InputDevice& d : svc_.devices()) {
        const std::optional<svc::DeviceSlot> at = svc::DeviceSlot::at(self++);
        if (!at || asked == BtIdleAsk::kMax)
            break;
        if (!d.facts().owns_identity(*at) || !svc::input::bt_idle_eligible(d.facts()))
            continue;
        Clock& c = clocks_[*at];
        if (now - c.last_key < after_.span())
            continue;
        const Ex<os::connect::BtAddr> addr = os::connect::BtAddr::parse(d.mac());
        if (!addr)
            continue;
        ask_.addrs[asked] = *addr;
        ++asked;

        c.last_key = now;
    }
    if (asked != 0)
        cell_->publish(ask_);
}

}
