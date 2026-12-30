// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <memory>
#include <optional>

#include "cores/mac/ring_ether_count.h"
#include "cores/mac/ring_ether_window.h"
#include "infra/error.h"
#include "infra/seat.h"
#include "os/clock.h"
#include "os/raw_monotonic_clock.h"
#include "svc/nic_card_setup.h"
#include "svc/nic_frame.h"
#include "svc/nic_grant.h"
#include "svc/nic_link_plan.h"
#include "svc/nic_personality.h"
#include "svc/nic_poll.h"
#include "svc/nic_port.h"
#include "svc/nic_window.h"

namespace mister::cores::mac {

class RingEtherCard final : public svc::INicPersonality {
    TASTY_SEAT_RESIDENT(Nic);

public:
    static constexpr std::chrono::milliseconds kOpenEvery{1000};

    static constexpr int kReceiveTurns = 16;

    explicit RingEtherCard(const svc::NicGrant& grant) noexcept;
    RingEtherCard(const RingEtherCard&) = delete;
    RingEtherCard& operator=(const RingEtherCard&) = delete;

    [[nodiscard]] Ex<void> start() override;

    [[nodiscard]] bool waiting_for_link() const noexcept override {
        TASTY_SEAT_BODY(RingEtherCard);
        return !up_;
    }

    void reset() noexcept override;
    [[nodiscard]] svc::NicPoll poll() noexcept override;
    void stop() noexcept override;
    void rest() noexcept override;

private:
    using Instant = os::RawMonotonicClock::time_point;

    [[nodiscard]] svc::NicLinkPlan plan_() const noexcept;

    void try_open_(Instant now) noexcept;

    [[nodiscard]] bool joined_(svc::NicPoll& pass) noexcept;
    void transmit_(svc::NicPoll& pass) noexcept;
    void receive_(svc::NicPoll& pass) noexcept;

    svc::INicWindow& window_;
    svc::INicPort& port_;
    svc::NicLink link_;
    const svc::NicCardSetup& setup_;
    const os::IClock& clock_;
    svc::NicFrame frame_{};
    Instant tried_{};
    bool up_ = false;
    std::optional<RingEtherEpoch> epoch_{};
    RingEtherCount tx_read_{};
    RingEtherCount rx_written_{};
};

[[nodiscard]] std::unique_ptr<svc::INicPersonality> make_ring_ether_card(
    const svc::NicGrant& grant
);

}
