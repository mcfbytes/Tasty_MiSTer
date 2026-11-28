// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>

#include "hal/fact.h"

namespace mister::hal {

struct I2cBusRange {
    std::uint8_t first = 0;
    std::uint8_t last = 0;
};

class TransmitterReach {
public:
    [[nodiscard]] static constexpr TransmitterReach hps_i2c(I2cBusRange buses) noexcept {
        return TransmitterReach{buses};
    }

    [[nodiscard]] static constexpr TransmitterReach fabric_owned() noexcept {
        return TransmitterReach{};
    }

    [[nodiscard]] constexpr std::optional<I2cBusRange> buses() const noexcept { return buses_; }

private:
    friend class Fact<TransmitterReach>;
    constexpr TransmitterReach() noexcept = default;

    constexpr explicit TransmitterReach(I2cBusRange buses) noexcept : buses_(buses) {}

    std::optional<I2cBusRange> buses_;
};

}
