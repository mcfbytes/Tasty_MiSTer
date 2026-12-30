// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "app/replay/replay_feeder.h"
#include "app/run_policy.h"
#include "argv_area.h"
#include "boot_parts.h"
#include "device_block.h"
#include "ground.h"
#include "infra/error.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "latched_seats.h"
#include "recorder_block.h"
#include "replay_block.h"
#include "replay_port.h"
#include "run_exit.h"
#include "session_mode.h"
#include "tasty_args.h"
#include "tasty_home_lane.h"
#include "tasty_osd.h"
#include "tasty_paths.h"
#include "tasty_refusal.h"
#include "tasty_return_home.h"
#include "tasty_runtime.h"
#include "tasty_session.h"
#include "tasty_sink.h"
#include "tasty_status_file.h"
#include "tasty_stock_control.h"

namespace mister::fw {

class ReplayMode final : public SessionMode {
    TASTY_SEAT_EXEMPT(boot);

public:
    explicit ReplayMode(
        const TastyArgs& args,
        const TastySession::Run& run,
        std::optional<ArgvArea> area = std::nullopt,
        const TastyRuntime& rt = {}
    ) noexcept
        : rt_(rt),
          stock_(rt_.stock),
          args_(args),
          run_(run),
          area_(area) {}

    ReplayMode(const ReplayMode&) = delete;
    ReplayMode& operator=(const ReplayMode&) = delete;

    [[nodiscard]] std::unique_ptr<Wires> wires(const BootParts&, Ground&) override { return {}; }

    [[nodiscard]] std::unique_ptr<Front> front(
        const BootParts& plat,
        Ground& ground,
        infra::OptRef<Wires> slice
    ) override;
    [[nodiscard]] std::unique_ptr<Tail> tail(
        const BootParts& plat,
        DeviceBlock& device,
        ReplayBlock& replay,
        RecorderBlock& rec
    ) override;

    [[nodiscard]] Traits traits() const noexcept override {

        return Traits{
            .program = "tasty",
            .windows_notice = hal::FallbackNotice::Quiet,
            .boot_args = app::BootArgs{},
            .stop_ends_ladder = true,
            .not_ready_quits_clean = false
        };
    }

    [[nodiscard]] const Voice& voice() const noexcept override { return voice_; }

    void title_process() noexcept override;
    [[nodiscard]] Exit prepare() override;
    [[nodiscard]] ExitCode refused(const Error& e, Refusal r) const override;

    [[nodiscard]] StopSet stop_signals() const noexcept override;

    void storage_ready(svc::Vfs&) const override {}

    [[nodiscard]] Ex<void> before_boot(app::SessionOwner&) const override { return {}; }

    [[nodiscard]] infra::OptRef<const std::string> boot_handoff(
        const app::SessionOwner&
    ) const noexcept override {
        return {};
    }

    [[nodiscard]] ExitCode exit_status(
        const Ex<void>& ran,
        FatalPath fatal
    ) const noexcept override;

private:
    class QuietVoice final : public Voice {
        TASTY_SEAT_EXEMPT(boot);

    public:
        explicit QuietVoice(const TastyArgs& args) noexcept : args_(args) {}

        void board(const hal::BoardProfile& board, const hal::CompatibleBlob& blob) const override;
        void unknown_board(const hal::CompatibleBlob& blob) const override;

        void irq_pins(const hal::IrqPinReport&) const override {}

        void kernel(os::KernelRt) const override {}

        void wrong_model(const hal::BoardProfile& board, std::string_view dt_model) const override;
        void fabric_not_ready(const hal::BoardProfile& board) const override;
        void link_stands_by(const hal::BoardProfile&) const override;
        void wedged(std::string_view line) const noexcept override;

        void unconfigured(const app::LinkSession&) const override {}

    private:
        const TastyArgs& args_;
    };

    struct FeederReplay final : IReplayPort {
        TASTY_SEAT_RESIDENT(Ui);

        explicit FeederReplay(app::replay::ReplayFeeder& feeder) noexcept : f(feeder) {}

        app::replay::ReplayFeeder& f;
        bool take_play(const app::replay::ReplayFeeder::Play& play) noexcept override;
        void take_stop() noexcept override;
        [[nodiscard]] app::MovieFrameCount movie_frames() const noexcept override;
        [[nodiscard]] bool active() const noexcept override;
        [[nodiscard]] std::optional<ReplayRefusal> refusal() const noexcept override;
        [[nodiscard]] SettingNo settings_set() const noexcept override;
        [[nodiscard]] std::string setting_line(SettingNo i) const override;
    };

    class NoFront final : public Front {
        TASTY_SEAT_EXEMPT(boot);

    public:
        explicit NoFront(app::RunPolicy policy) noexcept : policy_(policy) {}

        [[nodiscard]] DeviceBlock::Parts::Frontend device_front() noexcept override {
            return DeviceBlock::Parts::Frontend{.policy = policy_};
        }

        [[nodiscard]] infra::OptRef<app::launcher::ScanoutRelay> scanout() noexcept override {
            return {};
        }

        [[nodiscard]] std::unique_ptr<LatchedSeats> seats(const BootParts&, DeviceBlock&) override {
            return {};
        }

        [[nodiscard]] std::unique_ptr<Face> face(
            const BootParts& plat,
            DeviceBlock& device,
            HdSeat hd
        ) override;

    private:
        app::RunPolicy policy_;
    };

    class Sink final : public Face {
        TASTY_SEAT_EXEMPT(boot);

    public:
        explicit Sink(DeviceBlock& device) noexcept
            : tasty_sink_{device.video_pump(), infra::OptRef{device.parts().cells.link.identity}} {}

        [[nodiscard]] Parts parts() noexcept override {
            return Parts{.osd_close = null_osd_, .ui_sink = tasty_sink_};
        }

        void open() noexcept override {}

    private:
        NullOsdClose null_osd_;
        TastySink tasty_sink_;
    };

    class Owner final : public Tail {
        TASTY_SEAT_EXEMPT(boot);

    public:
        Owner(
            const BootParts& plat,
            DeviceBlock& device,
            ReplayBlock& replay,
            RecorderBlock& rec,
            RunExitCell& run_exit,
            const TastyArgs& args,
            const TastySession::Run& run,
            const TastyPaths& paths
        );

        [[nodiscard]] infra::OptRef<xthread::ICoworker> owner_tick() noexcept override {
            return infra::OptRef<xthread::ICoworker>{session_};
        }

    private:
        FeederReplay feeder_;
        TastyStatusFile status_;
        TastySession session_;
    };

    TastyRuntime rt_;
    StockControl stock_;
    TastyArgs args_;
    const TastySession::Run& run_;
    QuietVoice voice_{args_};
    std::optional<ArgvArea> area_;

    RunExitCell run_exit_{};

    std::optional<ReturnHome> home_{};
};

void tasty_arm_owner_signals() noexcept;

}
