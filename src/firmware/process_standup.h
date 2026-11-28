// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>

#include "app/board_ops.h"
#include "board_parts.h"
#include "boot_parts.h"
#include "rt_evidence.h"
#include "hal/board_profile.h"
#include "hal/board_link.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "os/linux_fbdev_probe.h"
#include "os/monotonic_clock.h"
#include "os/nanosleep_delay.h"
#include "os/linux_system_reset.h"
#include "reactor/executive.h"
#include "svc/vfs.h"

namespace mister::app {
class BoardReboot;
class BootHandoff;
class LinkSession;
}

namespace mister::fw {

class Hub;
class SessionMode;

class ProcessStandup {
    TASTY_SEAT_EXEMPT(boot);

public:
    using Exit = std::optional<int>;

    enum class ColdRebootCause : std::uint8_t { UnconfiguredFabric, ExecFailed };

    class StopSignals {
    public:
        StopSignals() noexcept;
        ~StopSignals();
        StopSignals(const StopSignals&) = delete;
        StopSignals& operator=(const StopSignals&) = delete;
        StopSignals(StopSignals&&) = delete;
        StopSignals& operator=(StopSignals&&) = delete;

        void disarm() noexcept;

    private:
        bool armed_ = true;
    };

    class ExitPath {
        TASTY_SEAT_EXEMPT(boot);

    public:
        class SessionStage {
            TASTY_SEAT_EXEMPT(boot);

        public:
            SessionStage(
                app::LinkSession& sup,
                app::BoardReboot& reboot,
                app::BootHandoff& handoff,
                const SessionMode& mode
            ) noexcept
                : sup_(sup),
                  reboot_(reboot),
                  handoff_(handoff),
                  mode_(mode) {}

            void settle_save_lane() const;

            void reboot_at_exit(ColdRebootCause why) const;

            void warn_if_unconfigured() const;

        private:
            friend class ExitPath;
            std::reference_wrapper<app::LinkSession> sup_;
            std::reference_wrapper<app::BoardReboot> reboot_;
            std::reference_wrapper<app::BootHandoff> handoff_;
            std::reference_wrapper<const SessionMode> mode_;
        };

        ExitPath() noexcept = default;

        explicit ExitPath(hal::IBoardLink& link) noexcept : link_(link) {}

        ExitPath(
            hal::IBoardLink& link,
            app::LinkSession& sup,
            app::BoardReboot& reboot,
            app::BootHandoff& handoff,
            const SessionMode& mode
        ) noexcept
            : link_(link),
              session_(std::in_place, sup, reboot, handoff, mode) {}

        [[nodiscard]] int fail() const;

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

    struct MainStopSignal final : app::IStopSignal {
        bool stop_requested() const override;
    };

    SessionMode& mode_;
    RtEvidence ev_{};
    infra::OptRef<const hal::BoardProfile> board_{};
    std::optional<hal::LinkStanding> link_standing_{};
    ExitPath exit_{};

    const os::MonotonicClock clock_{};
    os::NanosleepDelay delay_{};
    os::LinuxSystemReset reset_{};
    const os::LinuxFbdevProbe fbdev_{};
    std::optional<BoardParts> parts_{};
    std::optional<reactor::Executive> exec_{};
    std::optional<svc::Vfs> vfs_{};
    std::optional<const BootParts> boot_parts_{};
    MainStopSignal stop_signal_{};
    std::unique_ptr<Hub> hub_{};
};

}
