// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "app/boot_args.h"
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
#include "mode_face.h"
#include "mode_front.h"
#include "mode_wires.h"
#include "os/kernel_rt.h"
#include "run_exit.h"
#include "stop_signals.h"
#include "svc/vfs.h"

namespace mister::app {
class LinkSession;
class SessionOwner;
}

namespace mister::fw {

struct BootParts;
class DeviceBlock;
class RecorderBlock;
class ReplayBlock;

class SessionMode {
    TASTY_SEAT_EXEMPT(boot);

public:
    using Exit = std::optional<ExitCode>;

    using Wires = ModeWires;

    using Front = ModeFront;
    using Face = ModeFace;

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

    [[nodiscard]] virtual std::unique_ptr<Front> front(
        const BootParts& plat,
        Ground& ground,
        infra::OptRef<Wires> slice
    ) = 0;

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

    [[nodiscard]] virtual ExitCode refused(const Error& e, Refusal r) const = 0;

    [[nodiscard]] virtual StopSet stop_signals() const noexcept = 0;
    virtual void storage_ready(svc::Vfs& vfs) const = 0;

    [[nodiscard]] virtual Ex<void> before_boot(app::SessionOwner& owner) const = 0;

    [[nodiscard]] virtual infra::OptRef<const std::string> boot_handoff(
        const app::SessionOwner& owner
    ) const noexcept = 0;

    [[nodiscard]] virtual ExitCode exit_status(
        const Ex<void>& ran,
        FatalPath fatal
    ) const noexcept = 0;
};

}
