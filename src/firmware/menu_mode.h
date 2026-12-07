// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "app/boot_args.h"
#include "ground.h"
#include "infra/error.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "launcher_block.h"
#include "os/process_title.h"
#include "session_mode.h"

namespace mister::fw {

struct MenuWires;

class MenuMode final : public SessionMode {
    TASTY_SEAT_EXEMPT(boot);

public:
    MenuMode(int argc, char** argv) noexcept;
    MenuMode(const MenuMode&) = delete;
    MenuMode& operator=(const MenuMode&) = delete;

    [[nodiscard]] std::unique_ptr<Wires> wires(const BootParts& plat, Ground& ground) override;
    [[nodiscard]] std::unique_ptr<Front> front(const BootParts& plat, Ground& ground) override;
    [[nodiscard]] std::unique_ptr<Tail> tail(
        const BootParts& plat,
        DeviceBlock& device,
        ReplayBlock& replay,
        RecorderBlock& rec
    ) override;

    [[nodiscard]] Traits traits() const noexcept override {
        return Traits{
            .program = "mister",
            .windows_notice = hal::FallbackNotice::Announce,
            .boot_args = boot_args_,
            .stop_ends_ladder = false,
            .not_ready_quits_clean = true
        };
    }

    [[nodiscard]] const Voice& voice() const noexcept override { return voice_; }

    void title_process() noexcept override {}

    [[nodiscard]] Exit prepare() override { return {}; }

    [[nodiscard]] ExitCode refused(const Error& e, Refusal r) override;

    [[nodiscard]] StopSet stop_signals() const noexcept override;
    void storage_ready(svc::Vfs& vfs) override;
    [[nodiscard]] Ex<void> before_boot(app::SessionOwner& owner) override;
    [[nodiscard]] infra::OptRef<const std::string> boot_handoff(
        const app::SessionOwner& owner
    ) const noexcept override;

    [[nodiscard]] ExitCode exit_status(const Ex<void>& ran) const noexcept override {
        return ran ? ExitCode::Done : ExitCode::Refused;
    }

private:
    class Launcher final : public Front {
        TASTY_SEAT_EXEMPT(boot);

    public:
        Launcher(
            const BootParts& plat,
            infra::OptRef<os::ProcessTitle> title,
            Ground& ground,
            MenuWires& wires
        );

        [[nodiscard]] DeviceBlock::Parts::Frontend device_front() noexcept override;
        [[nodiscard]] infra::OptRef<app::launcher::ScanoutRelay> scanout() noexcept override;
        [[nodiscard]] std::unique_ptr<Face> face(
            const BootParts& plat,
            DeviceBlock& device
        ) override;

    private:
        void on_open_seat_fds(DeviceBlock& device) noexcept override;
        void on_latch(DeviceBlock& device) noexcept override;
        [[nodiscard]] std::optional<app::launcher::LauncherMain> on_make_launcher_main(
            const MainCx& cx
        ) noexcept override;

        LauncherBlock launcher_;
        infra::OptRef<os::ProcessTitle> title_;
        bool composed_;
        MenuWires& wires_;

        bool launcher_latched_ = false;
    };

    class StderrVoice final : public Voice {
        TASTY_SEAT_EXEMPT(boot);

    public:
        void board(const hal::BoardProfile& board, const hal::CompatibleBlob& blob) const override;
        void unknown_board(const hal::CompatibleBlob& blob) const override;
        void irq_pins(const hal::IrqPinReport& pinned) const override;
        void kernel(os::KernelRt kernel) const override;
        void wrong_model(const hal::BoardProfile& board, std::string_view dt_model) const override;
        void fabric_not_ready(const hal::BoardProfile& board) const override;
        void link_stands_by(const hal::BoardProfile& board) const override;
        void wedged(std::string_view line) const noexcept override;
        void unconfigured(const app::LinkSession& session) const override;
    };

    class NoTail final : public Tail {
        TASTY_SEAT_EXEMPT(boot);

    public:
        [[nodiscard]] infra::OptRef<xthread::ICoworker> owner_tick() noexcept override {
            return {};
        }
    };

    StderrVoice voice_{};
    Ex<os::ProcessTitle> title_;

    infra::OptRef<MenuWires> mode_wires_{};

    app::BootArgs boot_args_{};
};

}
