// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cerrno>
#include <chrono>
#include <cstdint>
#include <optional>
#include <utility>

#include "hal/transmitter_reach.h"
#include "infra/errno.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "os/i2c_device.h"
#include "os/smart_battery.h"

namespace mister::fw {

class HpsGaugeBus {
    TASTY_SEAT_RESIDENT(Diag);

public:
    [[nodiscard]] bool open(unsigned bus) noexcept;
    void close() noexcept;
    [[nodiscard]] Ex<std::uint16_t> read_word(os::I2cReg reg) noexcept;
    void pause(std::chrono::microseconds d) noexcept;

private:
    std::optional<os::I2cDevice> device_{};
};

template <class Bus>
class BatteryGaugeOver {
    TASTY_SEAT_RESIDENT(Diag);

public:
    static constexpr unsigned kTries = 20;
    static constexpr std::chrono::microseconds kPause{500};

    explicit BatteryGaugeOver(std::optional<hal::I2cBusRange> buses, Bus bus = Bus{}) noexcept
        : buses_(buses),
          bus_(std::move(bus)) {}

    BatteryGaugeOver(const BatteryGaugeOver&) = delete;
    BatteryGaugeOver& operator=(const BatteryGaugeOver&) = delete;

    [[nodiscard]] std::optional<os::SmartBattery> sample() noexcept {
        TASTY_SEAT_BODY(BatteryGaugeOver);
        if (presence_ == Presence::Unasked)
            find_();
        if (presence_ != Presence::Present)
            return std::nullopt;
        Heard heard{};
        const os::SmartBattery out = os::read_smart_battery(
            [&](os::I2cReg reg, const auto& usable) { return word_(reg, usable, heard); }
        );
        if (heard.answered && !heard.stuck)
            return out;
        bus_.close();
        presence_ = Presence::Absent;
        return std::nullopt;
    }

private:
    friend struct HostVitalsProbeTestAccess;

    enum class Presence : std::uint8_t { Unasked, Present, Absent };

    struct Heard {
        bool answered = false;
        bool stuck = false;
    };

    void find_() noexcept {
        presence_ = Presence::Absent;
        if (!buses_)
            return;
        for (unsigned bus = buses_->first; bus <= buses_->last; ++bus) {
            if (!bus_.open(bus))
                continue;
            if (bus_.read_word(os::SmartBatteryMap::kCharge)) {
                presence_ = Presence::Present;
                return;
            }
            bus_.close();
        }
    }

    template <class Usable>
    [[nodiscard]] std::optional<std::uint16_t> word_(
        os::I2cReg reg,
        const Usable& usable,
        Heard& heard
    ) noexcept {
        for (unsigned at = 0; at < kTries && !heard.stuck; ++at) {
            if (at != 0)
                bus_.pause(kPause);
            const Ex<std::uint16_t> word = bus_.read_word(reg);
            heard.answered = heard.answered || word.has_value();
            if (word && usable(*word))
                return *word;
            heard.stuck = !word && word.error().os_errno() == infra::Errno{ETIMEDOUT};
        }
        return std::nullopt;
    }

    std::optional<hal::I2cBusRange> buses_;
    Bus bus_;
    Presence presence_ = Presence::Unasked;
};

using BatteryGauge = BatteryGaugeOver<HpsGaugeBus>;

}
