// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "os/raw_monotonic_clock.h"
#include "svc/video/adv7513_io.h"
#include "svc/video/cec_message.h"
#include "svc/video/cec_route.h"
#include "svc/video/cec_types.h"

namespace mister::svc::video {

enum class CecRetry : std::uint8_t { Once, Retry };

enum class CecTxResult : std::uint8_t { Ok, Nack, Timeout };

enum class CecState : std::uint8_t {
    Disabled,
    AwaitingInit,
    Idle,
    WaitingTx,
};

class CecStateMachine {
    TASTY_SEAT_RESIDENT(Ui);

public:
    [[nodiscard]] Ex<void> poll_deadline(const adv7513::Io& io);

    infra::Tally max_rx_depth_seen() const noexcept { return infra::Tally{max_rx_depth_}; }

    CecState state() const noexcept { return state_; }

    void set_state(CecState s) noexcept { state_ = s; }

    [[nodiscard]] Ex<void> bring_up(
        const adv7513::Io& io,
        std::optional<CecClockKhz> clock,
        CecLogicalAddress la
    );

    [[nodiscard]] Ex<bool> transmit(
        const adv7513::Io& io,
        const CecMessage& m,
        CecRetry retry,
        os::RawMonotonicClock::time_point now
    );

    [[nodiscard]] Ex<std::optional<CecTxResult>> poll_tx(
        const adv7513::Io& io,
        os::RawMonotonicClock::time_point now
    );

    [[nodiscard]] Ex<void> shut_down(const adv7513::Io& io);

    [[nodiscard]] bool clock_absent() const noexcept { return probed_ && !detected_; }

    [[nodiscard]] CecLogicalAddress logical_address() const noexcept { return logical_; }

    infra::Tally tx_failures() const noexcept { return tx_failures_; }

    infra::Tally tx_fail_streak() const noexcept { return tx_fail_streak_; }

    const std::optional<CecMessage>& last_message() const noexcept { return last_; }

    infra::Tally rx_released() const noexcept { return rx_released_; }

    infra::Tally rx_rejected() const noexcept { return rx_rejected_; }

    static constexpr std::chrono::microseconds kReleasePulse{200};
    static constexpr unsigned kRxBuffers = 3;

    static constexpr std::chrono::milliseconds kTxTimeout{220};
    static constexpr std::chrono::milliseconds kTxTimeoutRetry{500};

    static constexpr std::chrono::milliseconds kProbeLimit{150};
    static constexpr std::chrono::microseconds kProbeStep{1'000};
    static constexpr std::chrono::milliseconds kProbeFastBelow{30};

    static constexpr std::chrono::microseconds kSoftResetHold{2'000};

private:
    [[nodiscard]] Ex<CecMessage> decode_rx(
        const adv7513::Io& io,
        os::I2cReg header,
        CecLength length
    );

    [[nodiscard]] Ex<void> answer_as_(const adv7513::Io& io, CecLogicalAddress la);

    [[nodiscard]] Ex<std::optional<CecClockKhz>> resolve_clock(
        const adv7513::Io& io,
        std::optional<CecClockKhz> asked
    );

    [[nodiscard]] Ex<std::optional<std::chrono::nanoseconds>> probe_once(const adv7513::Io& io);

    void finish_tx(CecTxResult r) noexcept;

    std::uint32_t max_rx_depth_ = 0;
    CecState state_ = CecState::Disabled;
    CecLogicalAddress logical_{};
    bool probed_ = false;
    std::optional<CecClockKhz> detected_{};
    std::uint8_t tx_counter_start_ = 0;
    os::RawMonotonicClock::time_point tx_deadline_{};
    infra::Tally tx_failures_{};
    infra::Tally tx_fail_streak_{};
    std::optional<CecMessage> last_{};
    infra::Tally rx_released_{};
    infra::Tally rx_rejected_{};
};

}
