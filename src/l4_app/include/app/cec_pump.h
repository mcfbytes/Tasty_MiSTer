// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "os/clock.h"
#include "os/key_injector.h"
#include "os/raw_monotonic_clock.h"
#include "svc/types.h"
#include "svc/video/adv7513_io.h"
#include "svc/video/cec_protocol.h"
#include "svc/video/cec_state_machine.h"

namespace mister::app {

class CecPump {
    TASTY_SEAT_RESIDENT(Ui);

public:
    struct Inputs {
        const svc::video::CecKnobs& knobs;

        std::optional<svc::video::adv7513::Io> io{};

        std::span<const std::byte> edid{};
        svc::Generation edid_gen{};
        bool hdmi_capable = false;
        bool apply_owed = false;
        bool menu_present = false;
        bool blanked = false;
        bool hdmi_off_enabled = false;
    };

    explicit CecPump(const os::IClock& clock) noexcept : clock_(clock) {}

    void serve(const Inputs& in, os::IKeyInjector& remote);

    [[nodiscard]] const svc::video::CecStateMachine& machine() const noexcept { return sm_; }

    [[nodiscard]] bool up() const noexcept { return up_; }

    [[nodiscard]] svc::video::CecPhysicalAddress physical_address() const noexcept {
        return physical_;
    }

    [[nodiscard]] std::optional<Error> last_error() const noexcept { return last_error_; }

    static constexpr std::chrono::milliseconds kKeyHold{500};
    static constexpr std::chrono::milliseconds kAdvertiseStep{120};
    static constexpr std::chrono::milliseconds kClaimStep{120};
    static constexpr std::chrono::milliseconds kClaimQueryWait{700};
    static constexpr std::chrono::milliseconds kRetry{3'000};

private:
    using Instant = os::RawMonotonicClock::time_point;
    using Io = svc::video::adv7513::Io;

    enum class Claim : std::uint8_t { Done, RequestBefore, WaitBefore, Image, Active };

    enum class Announce : std::uint8_t { Address, Name, Source, Done };

    void bring_up(const Inputs& in, const Io& io, Instant now, os::IKeyInjector& remote);
    void run(const Inputs& in, const Io& io, Instant now, os::IKeyInjector& remote);
    void advertise(const Io& io, Instant now, os::IKeyInjector& remote);
    void claim(const Io& io, Instant now, os::IKeyInjector& remote);
    void sleep_and_wake(const Inputs& in, const Io& io, Instant now, os::IKeyInjector& remote);
    void handle(
        const Inputs& in,
        const Io& io,
        const svc::video::CecMessage& m,
        Instant now,
        os::IKeyInjector& remote
    );
    void press(
        const Inputs& in,
        const svc::video::CecKeyChoice& choice,
        Instant now,
        os::IKeyInjector& remote
    );
    void release(os::IKeyInjector& remote) noexcept;
    void shut_down(const Inputs& in, os::IKeyInjector& remote) noexcept;

    void send(
        const Io& io,
        const svc::video::CecMessage& m,
        svc::video::CecRetry retry,
        Instant now,
        os::IKeyInjector& remote
    );
    void fail(const Error& e, Instant now, os::IKeyInjector& remote) noexcept;

    void drop(os::IKeyInjector& remote) noexcept;

    [[nodiscard]] bool idle() const noexcept {
        return up_ && sm_.state() == svc::video::CecState::Idle;
    }

    [[nodiscard]] bool active_source(bool assume_when_unknown) const noexcept;
    [[nodiscard]] svc::video::CecRoute route_to(svc::video::CecLogicalAddress dest) const noexcept;

    const os::IClock& clock_;
    svc::video::CecStateMachine sm_{};
    svc::video::CecPhysicalAddress physical_{};

    svc::video::CecPhysicalAddress active_{};
    svc::Generation edid_gen_seen_{};
    svc::video::CecClock clock_seen_{};
    std::optional<Error> last_error_{};
    Instant retry_at_{};
    Instant advertise_at_{};
    Instant claim_at_{};
    Instant release_at_{};
    Claim claim_ = Claim::Done;
    Announce announce_ = Announce::Done;
    bool up_ = false;
    bool fallback_ = false;
    bool gave_up_ = false;
    bool enabled_seen_ = false;
    bool apply_seen_ = false;
    bool claimed_ = false;
    bool blanked_seen_ = false;
    bool remote_open_ = false;
    std::optional<svc::EvdevCode> held_key_{};
};

}
