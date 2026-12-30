// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>

#include "app/board_ops.h"
#include "app/boot_handoff.h"
#include "app/deadline_miss_log.h"
#include "app/load_request.h"
#include "app/log_lane.h"
#include "app/services_view.h"
#include "board_parts.h"
#include "boot_parts.h"
#include "rt_evidence.h"
#include "hal/board_profile.h"
#include "hal/board_link.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/xthread/wake_flag.h"
#include "load_refusal_log.h"
#include "os/linux_fbdev_probe.h"
#include "os/monotonic_clock.h"
#include "os/nanosleep_delay.h"
#include "os/linux_system_reset.h"
#include "reactor/executive.h"
#include "reactor/round_timer.h"
#include "run_exit.h"
#include "stop_signals.h"
#include "svc/vfs.h"

namespace mister::app {
class LinkSession;
class SessionOwner;
}

namespace mister::fw {

class Hub;
class SessionMode;

class ProcessStandup {
    TASTY_SEAT_EXEMPT(boot);

public:
    class BootOutcome {
    public:
        constexpr BootOutcome() noexcept = default;

        constexpr BootOutcome(ExitCode status) noexcept : stop_{status} {}

        [[nodiscard]] static constexpr BootOutcome Leave(ExitCode status) noexcept {
            BootOutcome out{status};
            out.leaves_ = true;
            return out;
        }

        [[nodiscard]] constexpr bool continuing() const noexcept { return !stop_.has_value(); }

        [[nodiscard]] constexpr bool leaves_at_once() const noexcept { return leaves_; }

        [[nodiscard]] constexpr ExitCode status() const noexcept { return *stop_; }

    private:
        std::optional<ExitCode> stop_{};
        bool leaves_ = false;
    };

    using Exit = BootOutcome;

    enum class ColdRebootCause : std::uint8_t { UnconfiguredFabric, ExecFailed };

    class StopSignals {
    public:
        explicit StopSignals(StopSet set) noexcept;
        ~StopSignals();
        StopSignals(const StopSignals&) = delete;
        StopSignals& operator=(const StopSignals&) = delete;
        StopSignals(StopSignals&&) = delete;
        StopSignals& operator=(StopSignals&&) = delete;

        void disarm() noexcept;

    private:
        StopSet set_{};
        bool armed_ = false;
    };

    class ExitPath {
        TASTY_SEAT_EXEMPT(boot);

    public:
        class SessionStage {
            TASTY_SEAT_EXEMPT(boot);

        public:
            SessionStage(
                app::LinkSession& sup,
                app::SessionOwner& owner,
                app::BootHandoff& handoff,
                const SessionMode& mode
            ) noexcept
                : sup_(sup),
                  owner_(owner),
                  handoff_(handoff),
                  mode_(mode) {}

            void settle_save_lane() const;

            void settle_leaving() const;

            void reboot_at_exit(ColdRebootCause why) const;

            void warn_if_unconfigured() const;

        private:
            friend class ExitPath;
            std::reference_wrapper<app::LinkSession> sup_;
            std::reference_wrapper<app::SessionOwner> owner_;
            std::reference_wrapper<app::BootHandoff> handoff_;
            std::reference_wrapper<const SessionMode> mode_;
        };

        ExitPath() noexcept = default;

        explicit ExitPath(hal::IBoardLink& link) noexcept : link_(link) {}

        ExitPath(
            hal::IBoardLink& link,
            app::LinkSession& sup,
            app::SessionOwner& owner,
            app::BootHandoff& handoff,
            const SessionMode& mode
        ) noexcept
            : link_(link),
              session_(std::in_place, sup, owner, handoff, mode) {}

        [[nodiscard]] ExitCode fail() const;

        [[nodiscard]] const SessionStage& session() const;

    private:
        infra::OptRef<hal::IBoardLink> link_{};
        std::optional<SessionStage> session_{};
    };

    explicit ProcessStandup(SessionMode& mode) noexcept;
    ~ProcessStandup();
    ProcessStandup(const ProcessStandup&) = delete;
    ProcessStandup& operator=(const ProcessStandup&) = delete;
    ProcessStandup(ProcessStandup&&) = delete;
    ProcessStandup& operator=(ProcessStandup&&) = delete;

    [[nodiscard]] int run();

    struct OpenedRoot {
        svc::Vfs vfs;
        bool sd_fallback = false;
    };

    [[nodiscard]] static Ex<OpenedRoot> open_root(app::StorageDevice stored);

    enum class Successor : std::uint8_t {
        OnMenu,
        FinishesBoot,
    };

    [[nodiscard]] static constexpr Successor successor_of(
        bool waited,
        app::StorageDevice stored
    ) noexcept {
        return waited && stored == app::StorageDevice::Usb ? Successor::FinishesBoot
                                                           : Successor::OnMenu;
    }

    [[nodiscard]] static app::LoadRequest command_line_of(Successor next) noexcept;

    static bool latch_stop() noexcept;

    [[nodiscard]] static const std::atomic<int>& stop_latch() noexcept;

private:
    [[nodiscard]] Exit prelude() noexcept;
    [[nodiscard]] Exit identify_board();
    [[nodiscard]] Exit open_platform();
    [[nodiscard]] Exit gate_fabric();
    [[nodiscard]] Exit open_storage();
    [[nodiscard]] Exit assemble_hub();
    [[nodiscard]] Exit run_boot_ladder();
    [[nodiscard]] Exit spawn_seats();
    [[nodiscard]] Ex<void> supervise();
    [[nodiscard]] int shut_down(const Ex<void>& ran);

    [[noreturn]] void restart_program();

    [[nodiscard]] std::optional<ExitCode> step_answer(const Exit& out) const noexcept;

    struct MainStopSignal final : app::IStopSignal {
        bool stop_requested() const override;
    };

    SessionMode& mode_;

    std::optional<StopSignals> signals_{};
    RtEvidence ev_{};
    infra::OptRef<const hal::BoardProfile> board_{};
    std::optional<hal::LinkStanding> link_standing_{};

    std::optional<app::BootHandoff> handoff_{};
    ExitPath exit_{};

    const os::MonotonicClock clock_{};
    os::NanosleepDelay delay_{};
    os::LinuxSystemReset reset_{};
    const os::LinuxFbdevProbe fbdev_{};
    LoadRefusalLog refusals_{kDiagPath};

    xthread::WakeFlag rt_wake_{};
    reactor::RoundTimer round_timer_{};
    app::LogLane rt_lane_{};
    app::DeadlineMissLog miss_log_{rt_lane_.producer()};
    std::optional<BoardParts> parts_{};
    std::optional<reactor::Executive> exec_{};
    std::optional<svc::Vfs> vfs_{};
    bool storage_sd_fallback_ = false;

    bool power_on_waits_ = false;
    std::optional<const BootParts> boot_parts_{};
    MainStopSignal stop_signal_{};
    std::unique_ptr<Hub> hub_{};
};

}
