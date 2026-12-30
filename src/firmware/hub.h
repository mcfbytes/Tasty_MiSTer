// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <memory>
#include <optional>

#include "app/link_session.h"
#include "app/rt_main.h"
#include "app/session_owner.h"
#include "boot_parts.h"
#include "diag_sampler.h"
#include "ground.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "mains.h"
#include "mode_wires.h"
#include "open_verdict.h"
#include "residents.h"
#include "seat_set.h"
#include "session_mode.h"
#include "spine_park.h"
#include "svc/config_snapshot.h"
#include "thread_assembly.h"
#include "wires.h"

namespace mister::fw {

class Hub {
    TASTY_SEAT_EXEMPT(boot);

public:
    [[nodiscard]] static Ex<std::unique_ptr<Hub>> create(
        const BootParts& plat,
        app::IStopSignal& stop,
        SessionMode& mode
    );

    ~Hub();
    Hub(const Hub&) = delete;
    Hub& operator=(const Hub&) = delete;

    app::LinkSession& link_session() noexcept { return residents_.device.link_session(); }

    app::SessionOwner& owner() noexcept { return residents_.device.owner(); }

    void land_ui_writes() noexcept;

    xthread::WakeFlag& main_stop() noexcept { return ground_.wakes.main_stop; }

    [[nodiscard]] Ex<void> latch_boot_config() noexcept;

    [[nodiscard]] Ex<void> latch_config(const svc::ConfigSnapshot& c) noexcept;

    ThreadAssembly& threads() noexcept { return threads_; }

    DiagSampler& diag() noexcept { return residents_.diag_sampler; }

    app::RtMain& rt_main() noexcept { return mains_->rt; }

    ProcessMain& process_main() noexcept {
        return seated(mains_->main, "MAIN's main read past a refused open");
    }

    [[nodiscard]] FatalPath fatal_path() const noexcept {
        return wires_.mode ? wires_.mode->fatal_path() : FatalPath::Clear;
    }

    MainSlots seat_mains() noexcept { return mains_->slots(); }

private:
    Hub(const BootParts& plat, app::IStopSignal& stop, SessionMode& mode);

    Ground ground_;

    Wires wires_;

    Residents residents_;

    std::optional<Mains> mains_;

    ThreadAssembly threads_;
};

}
