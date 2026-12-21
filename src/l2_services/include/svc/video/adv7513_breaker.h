// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>

#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "svc/video/i2c_adapter.h"
#include "svc/types.h"

namespace mister::svc::video::adv7513 {

class I2cBreaker final : public II2cAdapter {
    TASTY_SEAT_RESIDENT(Ui);

public:
    static constexpr std::uint32_t kTripAfter = 3;

    struct Failure {
        os::I2cAddr addr{};
        bool write = false;
        os::I2cReg reg{};
        OsErrno err{};

        [[nodiscard]] constexpr std::uint8_t op_byte() const noexcept {
            return addr.op_byte(write);
        }
    };

    explicit I2cBreaker(II2cAdapter& inner) noexcept : inner_(inner) {}

    I2cBreaker(const I2cBreaker&) = delete;
    I2cBreaker& operator=(const I2cBreaker&) = delete;

    [[nodiscard]] Ex<std::uint8_t> probe(unsigned bus, os::I2cAddr addr) override;
    [[nodiscard]] Ex<void> open(unsigned bus, os::I2cAddr addr) override;
    [[nodiscard]] Ex<std::uint8_t> read(os::I2cAddr addr, os::I2cReg reg) override;
    [[nodiscard]] Ex<void> write(os::I2cAddr addr, os::I2cReg reg, std::uint8_t val) override;

    void reset() noexcept;

    void hold() noexcept { open_ = true; }

    bool tripped() const noexcept { return open_; }

    infra::Tally failures() const noexcept { return failures_; }

    infra::Tally trips() const noexcept { return trips_; }

    infra::Tally refused() const noexcept { return refused_; }

    const std::optional<Failure>& first() const noexcept { return first_; }

    OsErrno last_errno() const noexcept { return last_errno_; }

private:
    void note(bool ok, os::I2cAddr addr, bool write, os::I2cReg reg, const Error* e) noexcept;

    II2cAdapter& inner_;
    bool open_ = false;
    std::uint32_t run_ = 0;
    infra::Tally failures_{};
    infra::Tally trips_{};
    infra::Tally refused_{};
    std::optional<Failure> first_{};
    OsErrno last_errno_{};
};

}
