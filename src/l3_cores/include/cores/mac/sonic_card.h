// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <chrono>
#include <concepts>
#include <cstddef>
#include <optional>
#include <span>

#include "cores/mac/sonic_bus.h"
#include "cores/mac/sonic_chip.h"
#include "cores/mac/sonic_command.h"
#include "cores/mac/sonic_ring.h"
#include "cores/mac/sonic_word.h"
#include "infra/byte_count.h"
#include "infra/error.h"
#include "infra/fixed_ring.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "os/clock.h"
#include "os/raw_monotonic_clock.h"
#include "svc/nic_card_setup.h"
#include "svc/nic_frame.h"
#include "svc/nic_grant.h"
#include "svc/nic_link_plan.h"
#include "svc/nic_mac.h"
#include "svc/nic_personality.h"
#include "svc/nic_poll.h"
#include "svc/nic_port.h"
#include "svc/nic_window.h"

namespace mister::cores::mac {

template <class F>
concept SonicFront = std::constructible_from<F, svc::INicWindow&, svc::INicPort&, const os::IClock&>
    && requires(F f,
                SonicChip& chip,
                const svc::NicCardSetup& setup,
                const svc::MacAddress& station,
                const SonicCommand& command,
                svc::INicWindow& window,
                svc::INicPort& port) {
           { F::kAcknowledge } -> std::convertible_to<SonicAcknowledge>;
           { F::complete(setup) } -> std::same_as<bool>;
           { F::station(setup, port) } -> std::same_as<svc::MacAddress>;
           F::hide(window);
           { f.bus() } -> std::same_as<ISonicBus&>;
           { f.ring() } -> std::same_as<SonicRing&>;
           f.restart(setup);
           f.stage(setup, station);
           f.publish(chip);
           f.show();
           { f.heard(chip, command) } -> std::same_as<SonicWord>;
           f.machine_reset();
           f.begin_pass();
           { f.take_sent() } -> std::same_as<infra::Tally>;
       };

template <SonicFront Front>
class SonicCard final : public svc::INicPersonality {
    TASTY_SEAT_RESIDENT(Nic);

public:
    static constexpr std::size_t kHeld = 64;
    static constexpr std::size_t kHeldBytes = 1600;
    static constexpr std::chrono::milliseconds kHeldAge{2000};

    static constexpr std::chrono::milliseconds kOpenEvery{1000};

    static constexpr std::chrono::microseconds kReceiveBudget{1000};
    static constexpr int kTransmitTurns = 32;
    static constexpr std::size_t kDrainMax = 256;

    explicit SonicCard(const svc::NicGrant& grant) noexcept;
    SonicCard(const SonicCard&) = delete;
    SonicCard& operator=(const SonicCard&) = delete;

    [[nodiscard]] Ex<void> start() override;

    [[nodiscard]] bool waiting_for_link() const noexcept override {
        TASTY_SEAT_BODY(SonicCard);
        return !up_;
    }

    void reset() noexcept override;
    [[nodiscard]] svc::NicPoll poll() noexcept override;
    void stop() noexcept override;
    void rest() noexcept override;

private:
    using Instant = os::RawMonotonicClock::time_point;

    struct Held {
        std::array<std::byte, kHeldBytes> bytes{};
        infra::ByteCount size{};
        Instant at{};
        [[nodiscard]] std::span<const std::byte> view() const noexcept;
    };

    [[nodiscard]] svc::NicLinkPlan plan_() const noexcept;

    void try_open_(Instant now) noexcept;
    void bring_up_() noexcept;
    void drain_(svc::NicPoll& pass) noexcept;
    void advance_(Instant now) noexcept;
    void flush_held_(Instant now, svc::NicPoll& pass) noexcept;
    void receive_(svc::NicPoll& pass) noexcept;
    void hold_(std::span<const std::byte> frame, Instant now) noexcept;
    [[nodiscard]] SonicChip::Receipt offer_(
        std::span<const std::byte> frame,
        svc::NicPoll& pass
    ) noexcept;

    svc::INicWindow& window_;
    svc::INicPort& port_;
    svc::NicLink link_;
    const svc::NicCardSetup& setup_;
    const os::IClock& clock_;
    Front front_;
    SonicChip chip_;
    svc::MacAddress station_{};
    svc::NicFrame frame_{};
    infra::FixedRing<Held, kHeld> held_{};
    Instant tried_{};
    std::optional<Instant> ticked_{};
    bool up_ = false;
};

}
