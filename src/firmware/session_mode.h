// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "app/boot_args.h"
#include "app/cmd_verb_sink.h"
#include "app/api/api_main.h"
#include "app/connect/connect_main.h"
#include "app/event_sink.h"
#include "app/hd/hd_osd_main.h"
#include "app/hd/hd_osd_status.h"
#include "app/hd/hd_renderer_fault.h"
#include "app/launcher/launcher_main.h"
#include "app/osd_close.h"
#include "app/ui_page_record.h"
#include "app/recents/verdict_sinks.h"
#include "app/replay_status.h"
#include "device_block.h"
#include "ground.h"
#include "hal/board_profile.h"
#include "hal/board_windows.h"
#include "hal/compatible_blob.h"
#include "hal/irq_pin.h"
#include "infra/xthread/coworker.h"
#include "infra/error.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "main_cx.h"
#include "mode_wires.h"
#include "os/kernel_rt.h"
#include "run_exit.h"
#include "stop_signals.h"
#include "svc/config_snapshot.h"
#include "svc/vfs.h"

namespace mister::app {
class HpsFramebuffer;

namespace launcher {
class LauncherScreen;
}
class LinkSession;
class MglPump;
class SaveStateAttach;
class ScreenshotPump;

namespace launcher {
class ScanoutRelay;
}
class SessionOwner;
class IUiRoundPort;
}

namespace mister::fw {

struct BootParts;
class RecorderBlock;
class ReplayBlock;

class SessionMode {
    TASTY_SEAT_EXEMPT(boot);

public:
    using Exit = std::optional<ExitCode>;

    using Wires = ModeWires;

    class Face {
        TASTY_SEAT_EXEMPT(boot);

    public:
        struct Parts {
            app::IOsdClose& osd_close;
            app::IEventSink& ui_sink;
            infra::OptRef<app::IEventSink> shot_sink{};
            infra::OptRef<app::MglPump> mgl{};
            infra::OptRef<app::HpsFramebuffer> fb{};
            infra::OptRef<app::launcher::LauncherScreen> launcher_screen{};

            infra::OptRef<xthread::ICoworker> terminal{};
            infra::OptRef<xthread::ICoworker> api_desk{};
            infra::OptRef<xthread::ICoworker> mt32{};
            infra::OptRef<xthread::ICoworker> cd_notices{};
            infra::OptRef<app::IUiRoundPort> ui_round{};
            infra::OptRef<app::SaveStateAttach> save_states{};

            app::recents::VerdictSinks verdicts{};
            infra::OptRef<const app::UiPageCell> ui_pages{};
            infra::OptRef<const app::hd::HdOsdStatusCell> hd{};
            infra::OptRef<const app::hd::HdFatalCell> hd_fatal{};
        };

        virtual ~Face() = default;
        [[nodiscard]] virtual Parts parts() noexcept = 0;

        void open() noexcept {
            expect_(Stage::Born, "Face::open after the route or the latch");
            on_open();
            stage_ = Stage::Opened;
        }

        void route_pages_to(app::ICmdVerbSink& route) noexcept {
            expect_(Stage::Opened, "Face::route_pages_to before Face::open");
            on_route_pages(route);
            stage_ = Stage::Routed;
        }

        void latch(const svc::ConfigSnapshot& c) noexcept {
            expect_(Stage::Routed, "Face::latch before Face::route_pages_to");
            on_latch(c);
            stage_ = Stage::Latched;
        }

        [[nodiscard]] std::optional<app::hd::HdOsdMain> make_hd_main(const MainCx& cx) noexcept {
            expect_(Stage::Latched, "Face::make_hd_main before Face::latch");
            return on_make_hd_main(cx);
        }

        [[nodiscard]] std::optional<app::connect::ConnectMain> make_connect_main(
            const MainCx& cx
        ) noexcept {
            expect_(Stage::Latched, "Face::make_connect_main before Face::latch");
            return on_make_connect_main(cx);
        }

        [[nodiscard]] std::optional<app::api::ApiMain> make_api_main(const MainCx& cx) noexcept {
            expect_(Stage::Latched, "Face::make_api_main before Face::latch");
            return on_make_api_main(cx);
        }

        void lend_to_api(app::ScreenshotPump& shots, const app::ReplayStatusCell& replay) noexcept {
            expect_(Stage::Routed, "Face::lend_to_api before Face::route_pages_to");
            on_lend_to_api(shots, replay);
        }

    private:
        enum class Stage : std::uint8_t { Born, Opened, Routed, Latched };

        void expect_(Stage want, const char* call) const noexcept {
            if (stage_ != want)
                fatal(Error{Errc::contract, ERR_SITE(), 0}, call);
        }

        virtual void on_open() noexcept = 0;
        virtual void on_route_pages(app::ICmdVerbSink& route) noexcept = 0;
        virtual void on_latch(const svc::ConfigSnapshot& c) noexcept = 0;

        [[nodiscard]] virtual std::optional<app::hd::HdOsdMain> on_make_hd_main(
            const MainCx&
        ) noexcept {
            return std::nullopt;
        }

        [[nodiscard]] virtual std::optional<app::connect::ConnectMain> on_make_connect_main(
            const MainCx&
        ) noexcept {
            return std::nullopt;
        }

        [[nodiscard]] virtual std::optional<app::api::ApiMain> on_make_api_main(
            const MainCx&
        ) noexcept {
            return std::nullopt;
        }

        virtual void on_lend_to_api(app::ScreenshotPump&, const app::ReplayStatusCell&) noexcept {}

        Stage stage_ = Stage::Born;
    };

    class Front {
        TASTY_SEAT_EXEMPT(boot);

    public:
        virtual ~Front() = default;
        [[nodiscard]] virtual DeviceBlock::Parts::Frontend device_front() noexcept = 0;
        [[nodiscard]] virtual infra::OptRef<app::launcher::ScanoutRelay> scanout() noexcept = 0;

        [[nodiscard]] virtual std::unique_ptr<Face> face(
            const BootParts& plat,
            DeviceBlock& device
        ) = 0;

        void open_seat_fds(DeviceBlock& device) noexcept {
            expect_(Stage::Born, "Front::open_seat_fds after the latch");
            on_open_seat_fds(device);
            stage_ = Stage::FdsOpen;
        }

        void latch(DeviceBlock& device) noexcept {
            expect_(Stage::FdsOpen, "Front::latch before Front::open_seat_fds");
            on_latch(device);
            stage_ = Stage::Latched;
        }

        [[nodiscard]] std::optional<app::launcher::LauncherMain> make_launcher_main(
            const MainCx& cx
        ) noexcept {
            expect_(Stage::Latched, "Front::make_launcher_main before Front::latch");
            return on_make_launcher_main(cx);
        }

    private:
        enum class Stage : std::uint8_t { Born, FdsOpen, Latched };

        void expect_(Stage want, const char* call) const noexcept {
            if (stage_ != want)
                fatal(Error{Errc::contract, ERR_SITE(), 0}, call);
        }

        virtual void on_open_seat_fds(DeviceBlock& device) noexcept { (void)device; }

        virtual void on_latch(DeviceBlock& device) noexcept = 0;

        [[nodiscard]] virtual std::optional<app::launcher::LauncherMain> on_make_launcher_main(
            const MainCx&
        ) noexcept {
            return std::nullopt;
        }

        Stage stage_ = Stage::Born;
    };

    class Tail {
        TASTY_SEAT_EXEMPT(boot);

    public:
        virtual ~Tail() = default;
        [[nodiscard]] virtual infra::OptRef<xthread::ICoworker> owner_tick() noexcept = 0;
    };

    struct Traits {

        const char* program;
        hal::FallbackNotice windows_notice;

        app::BootArgs boot_args;

        bool stop_ends_ladder;

        bool not_ready_quits_clean;
    };

    class Voice {
        TASTY_SEAT_EXEMPT(boot);

    public:
        virtual ~Voice() = default;
        virtual void board(
            const hal::BoardProfile& board,
            const hal::CompatibleBlob& blob
        ) const = 0;
        virtual void unknown_board(const hal::CompatibleBlob& blob) const = 0;
        virtual void irq_pins(const hal::IrqPinReport& pinned) const = 0;
        virtual void kernel(os::KernelRt kernel) const = 0;

        virtual void wrong_model(
            const hal::BoardProfile& board,
            std::string_view dt_model
        ) const = 0;
        virtual void fabric_not_ready(const hal::BoardProfile& board) const = 0;

        virtual void link_stands_by(const hal::BoardProfile& board) const = 0;

        virtual void wedged(std::string_view line) const noexcept = 0;

        virtual void unconfigured(const app::LinkSession& session) const = 0;
    };

    struct Refusal {
        const char* what;
        const char* cite = "";
    };

    virtual ~SessionMode() = default;

    [[nodiscard]] virtual std::unique_ptr<Wires> wires(const BootParts& plat, Ground& ground) = 0;

    [[nodiscard]] virtual std::unique_ptr<Front> front(const BootParts& plat, Ground& ground) = 0;

    [[nodiscard]] virtual std::unique_ptr<Tail> tail(
        const BootParts& plat,
        DeviceBlock& device,
        ReplayBlock& replay,
        RecorderBlock& rec
    ) = 0;

    [[nodiscard]] virtual Traits traits() const noexcept = 0;
    [[nodiscard]] virtual const Voice& voice() const noexcept = 0;

    virtual void title_process() noexcept = 0;

    [[nodiscard]] virtual Exit prepare() = 0;

    [[nodiscard]] virtual ExitCode refused(const Error& e, Refusal r) = 0;

    [[nodiscard]] virtual StopSet stop_signals() const noexcept = 0;
    virtual void storage_ready(svc::Vfs& vfs) = 0;

    [[nodiscard]] virtual Ex<void> before_boot(app::SessionOwner& owner) = 0;

    [[nodiscard]] virtual infra::OptRef<const std::string> boot_handoff(
        const app::SessionOwner& owner
    ) const noexcept = 0;
    [[nodiscard]] virtual ExitCode exit_status(const Ex<void>& ran) const noexcept = 0;
};

}
