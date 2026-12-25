// SPDX-License-Identifier: GPL-3.0-or-later
#include "battery_gauge.h"

#include <utility>

#include "infra/prelude.h"
#include "os/delay.h"

namespace mister::fw {

bool HpsGaugeBus::open(unsigned bus) noexcept {
    TASTY_SEAT_BODY(HpsGaugeBus);
    Ex<os::I2cDevice> dev = os::I2cDevice::open(bus, os::SmartBatteryMap::kAddr);
    if (!dev)
        return false;
    device_.emplace(std::move(*dev));
    return true;
}

void HpsGaugeBus::close() noexcept {
    TASTY_SEAT_BODY(HpsGaugeBus);
    device_.reset();
}

Ex<std::uint16_t> HpsGaugeBus::read_word(os::I2cReg reg) noexcept {
    TASTY_SEAT_BODY(HpsGaugeBus);
    if (!device_)
        return std::unexpected(infra::errno_error(Errc::io, ERR_SITE(), ENODEV));
    return device_->read_word(reg);
}

void HpsGaugeBus::pause(std::chrono::microseconds d) noexcept {
    TASTY_SEAT_BODY(HpsGaugeBus);
    os::sleep_for(d);
}

}
