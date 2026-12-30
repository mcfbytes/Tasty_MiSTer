// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

#include "cores/minimig/a2065_line.h"
#include "cores/minimig/a2065_mac_munge.h"
#include "cores/minimig/a2065_window.h"
#include "cores/minimig/lance_registers.h"
#include "cores/minimig/lance_ring.h"
#include "infra/byte_count.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "svc/nic_frame.h"
#include "svc/nic_port.h"

namespace mister::cores::minimig {

class LanceRings {
    TASTY_SEAT_RESIDENT(Nic);

public:
    static constexpr infra::ByteCount kMinFrame{60};

    static constexpr infra::ByteCount kMinReceive{20};

    enum class Walk : std::uint8_t { Idle, Consumed, Sent };

    LanceRings(A2065Window ram, svc::INicPort& port) noexcept : ram_(ram), port_(port) {}

    LanceRings(const LanceRings&) = delete;
    LanceRings& operator=(const LanceRings&) = delete;

    [[nodiscard]] Walk transmit(
        LanceRegisters& regs,
        const A2065MacMunge& munge,
        A2065Line& line
    ) noexcept;

    [[nodiscard]] bool tx_ready(LanceRegisters& regs) noexcept;

    void receive(
        LanceRegisters& regs,
        const A2065MacMunge& munge,
        std::span<const std::byte> frame,
        A2065Line& line
    ) noexcept;

    [[nodiscard]] bool rx_has_space(LanceRegisters& regs) const noexcept;

    [[nodiscard]] bool rx_unserviced(LanceRegisters& regs) const noexcept;

    void reset_loopback_count() noexcept { loopback_.set(infra::Tally{}); }

    [[nodiscard]] infra::Tally sent() const noexcept { return sent_; }

    [[nodiscard]] infra::Tally delivered() const noexcept { return delivered_; }

    [[nodiscard]] infra::Tally dropped_rx_off() const noexcept { return rx_off_; }

    [[nodiscard]] infra::Tally dropped_ring_full() const noexcept { return ring_full_; }

    [[nodiscard]] infra::Tally loopback_frames() const noexcept { return loopback_; }

private:
    [[nodiscard]] bool find_start_(LanceRing& ring) const noexcept;

    [[nodiscard]] bool starts_frame_(const LanceRing& ring) const noexcept;

    [[nodiscard]] bool accepted_(
        const LanceRegisters& regs,
        std::span<const std::byte> frame
    ) const noexcept;

    A2065Window ram_;
    svc::INicPort& port_;
    svc::NicFrame tx_{};
    svc::NicFrame rx_{};
    infra::Tally sent_{};
    infra::Tally delivered_{};
    infra::Tally rx_off_{};
    infra::Tally ring_full_{};
    infra::Tally loopback_{};
};

}
