// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "infra/error.h"
#include "hal/core_signals.h"
#include "hal/spi_transport.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "proto/rtc_image.h"
#include "proto/session_terms.h"
#include "proto/status_bit.h"
#include "proto/status_edit.h"
#include "proto/link/frame_route.h"
#include "proto/link/status_register.h"
#include "proto/link/wire.h"
#include "proto/status_word.h"
#include "proto/types.h"
#include "infra/seat.h"
#include "infra/tally.h"

namespace mister::proto::link {

enum class SessionPhase : std::uint8_t {
    Detached,
    Start,
    Identified,
    MemSized,
    HeldInReset,
    ConfStrRead,
    Running,
    Failed,
};

class CoreSession {
    TASTY_SEAT_RESIDENT(RT);

public:
    [[nodiscard]] static CoreSession detached(
        hal::ICoreSignals& signals,
        infra::OptRef<FrameRoute> frames = {}
    ) {
        return CoreSession(signals, frames);
    }

    [[nodiscard]] static CoreSession adopted(
        hal::ICoreSignals& signals,
        MemSizeCookie cookie,
        infra::OptRef<FrameRoute> frames = {}
    ) {
        return CoreSession(signals, cookie, frames);
    }

    SessionPhase phase() const noexcept { return phase_; }

    [[nodiscard]] bool negotiating() const noexcept;

    [[nodiscard]] Ex<CoreType> accept_identity(Wire& wire, const Ex<hal::CoreTypeByte>& id);

    [[nodiscard]] Ex<void> configure_after_identity(Wire& wire);

    [[nodiscard]] Ex<bool> settle_configure(Wire& wire);

    [[nodiscard]] bool configure_posted() const noexcept {
        return memsz_post_ != MemSizePost::None;
    }

    void abandon_configure(Wire& wire) noexcept;

    [[nodiscard]] Ex<void> set_memory_size(Wire& wire, MemSizeCookie cookie);

    [[nodiscard]] Ex<void> assert_reset(Wire& wire);

    [[nodiscard]] Ex<void> accept_conf_str(
        Wire& wire,
        const Ex<std::span<const std::uint8_t>>& body
    );

    [[nodiscard]] bool conf_str_window_open() const noexcept;

    [[nodiscard]] Ex<void> load_saved_config(Wire& wire);

    [[nodiscard]] Ex<void> send_rtc_image(Wire& wire, const RtcImage& image);

    [[nodiscard]] Ex<void> release_reset(Wire& wire);

    [[nodiscard]] Ex<void> run_held(Wire& wire);

    void refuse(Wire& wire) noexcept {
        abandon_configure(wire);
        (void)advance(SessionStep::Fatal);
    }

    [[nodiscard]] infra::Tally refused_steps() const noexcept { return refused_steps_; }

    CoreType type() const noexcept { return type_; }

    [[nodiscard]] const SessionTerms& terms() const noexcept { return terms_; }

    bool dual_sdram() const noexcept { return dual_sdram_; }

    const hal::CoreCapabilities& capabilities() const noexcept { return caps_; }

    const StatusRegister& status() const noexcept { return status_; }

    void stage(const StatusEdit& edit) noexcept;

    [[nodiscard]] Ex<void> apply(Wire& wire, const StatusEdit& edit);

    void post(Wire& wire, const StatusEdit& edit) noexcept;

    [[nodiscard]] infra::Tally deferred_bursts() const noexcept { return deferred_bursts_; }

    [[nodiscard]] Ex<void> pulse(Wire& wire, StatusBit bit);

    [[nodiscard]] Ex<void> adopt_from_core(Wire& wire, const StatusWord& core);

    [[nodiscard]] Ex<void> flush_owed(Wire& wire);

    static constexpr std::size_t kConfStrCap = 10240;

    void set_suppress_status_wire(bool on) noexcept { suppress_status_wire_ = on; }

    [[nodiscard]] bool suppress_status_wire() const noexcept { return suppress_status_wire_; }

    [[nodiscard]] Ex<void> flush_status(Wire& wire);

private:
    enum class SessionStep : std::uint8_t {
        Identity,
        MemorySize,
        ResetAssert,
        ConfStrWindow,
        ConfStr,
        SavedConfig,
        RtcImage,
        ReleaseReset,
        Fatal,
        kCount,
    };

    enum class MemSizePost : std::uint8_t { None, Opcode, Cookie };

    CoreSession(hal::ICoreSignals& signals, infra::OptRef<FrameRoute> frames)
        : signals_(&signals),
          frames_(frames) {}

    CoreSession(hal::ICoreSignals& signals, MemSizeCookie cookie, infra::OptRef<FrameRoute> frames)
        : signals_(&signals),
          frames_(frames),
          phase_(SessionPhase::Start),
          cookie_(cookie) {}

    [[nodiscard]] Ex<void> fail(Wire& wire, Error e);

    void memsz_at_(Wire& wire, MemSizePost at) noexcept;

    [[nodiscard]] Ex<void> send_rtc_frames_(Wire& wire, ILinkFrame& frame, const RtcImage& image);

    [[nodiscard]] bool can_advance_(SessionStep step) const noexcept;

    [[nodiscard]] static std::optional<SessionPhase> next_phase_(
        SessionPhase from,
        SessionStep step
    ) noexcept;

    [[nodiscard]] Ex<void> refused_();

    [[nodiscard]] Ex<void> advance(SessionStep step);

    [[nodiscard]] Ex<void> gate_(SessionStep step);

    [[nodiscard]] bool conf_str_type_closed_() const noexcept {
        return phase_ == SessionPhase::Identified && type_ == CoreType::EightBit;
    }

    hal::ICoreSignals* signals_;

    infra::OptRef<FrameRoute> frames_{};
    SessionPhase phase_ = SessionPhase::Detached;
    MemSizeCookie cookie_{};
    CoreType type_ = CoreType::Unknown;
    SessionTerms terms_{};
    bool dual_sdram_ = false;
    bool suppress_status_wire_ = false;
    MemSizePost memsz_post_ = MemSizePost::None;
    infra::Tally deferred_bursts_{};
    infra::Tally refused_steps_{};
    hal::CoreCapabilities caps_{};
    StatusRegister status_;
};

}
