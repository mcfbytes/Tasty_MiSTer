// SPDX-License-Identifier: GPL-3.0-or-later
#include "boot_run.h"

#include <unistd.h>

#include <atomic>
#include <utility>

#include "app/front_end_image.h"
#include "app/board_ops.h"
#include "app/boot_args.h"
#include "app/boot_start.h"
#include "app/link_session.h"
#include "app/rt_main.h"
#include "app/session_owner.h"
#include "app/session_state.h"
#include "hal/board_link.h"
#include "hal/bridge_sequencer.h"
#include "hub.h"
#include "infra/prelude.h"
#include "process_main.h"
#include "report.h"
#include "run_exit.h"
#include "session_mode.h"

namespace mister::fw {

BootRun::BootRun(Wiring wiring) noexcept : wiring_(std::move(wiring)) {}

ProcessStandup::Exit BootRun::run(hal::LinkStanding standing) {
    const SessionMode& mode = wiring_.mode;
    app::LinkSession& session = wiring_.session;
    app::SessionOwner& owner = wiring_.owner;
    Hub& hub = wiring_.hub;

    {

        const mister::SeatScope boot_stands_in_for_rt{mister::SeatTag::RT};

        const app::BootArgs argv = mode.traits().boot_args;
        const app::BootArgs boot_args = argv.or_home(standing, app::kFrontEndImageText);

        if (const Ex<void> silenced = mode.before_boot(owner); !silenced) {
            report("MAIN: StdoutRouter::install_initial_silence", silenced.error());
            return wiring_.exit.fail();
        }
        const auto b = session.boot(boot_args);
        if (!b) {
            report("LinkSession::boot", b.error());
            return wiring_.exit.fail();
        }

        {

            const mister::SeatScope main_as_main{mister::SeatTag::Main};
            owner.start_boot(app::BootStart::of(*b, argv, wiring_.awaits_usb));
        }

        bool boot_config_latched = false;
        for (;;) {
            {

                const mister::SeatScope main_as_main{mister::SeatTag::Main};
                fw::ProcessMain::pass(owner);

                if (!boot_config_latched && owner.boot_config_parsed()) {
                    boot_config_latched = true;
                    if (const auto exe = mode.boot_handoff(owner)) {

                        const app::ExitReboot
                            failed = wiring_.handoff.handoff_to_alternate_executable(
                                exe->c_str(),
                                argv,
                                [this, &session] {
                                    const mister::SeatScope session_as_rt{mister::SeatTag::RT};
                                    session.hold_core();
                                    wiring_.link.quiesce();
                                },
                                [this] { wiring_.bridges.leave_for_handoff(); }
                            );

                        if (failed == app::ExitReboot::Cold) {
                            wiring_.exit.session().reboot_at_exit(
                                ProcessStandup::ColdRebootCause::ExecFailed
                            );
                        }
                        ::_exit(process_status(ExitCode::Refused));
                    }
                    if (const Ex<void> latched = hub.latch_boot_config(); !latched) {
                        report("Hub::latch_boot_config", latched.error());
                        return wiring_.exit.fail();
                    }
                }
            }

            if (ProcessStandup::stop_latch().load(std::memory_order_seq_cst) != 0
                && mode.traits().stop_ends_ladder) {
                hub.main_stop().request();
                break;
            }
            auto r = wiring_.rt.pump_boot();
            if (r)
                break;

            if (r.error().code == Errc::cancelled) {
                report("RtMain::pump_boot (stop requested)", r.error());
                return wiring_.exit.fail();
            }
            if (r.error().code == Errc::would_block)
                continue;

            report("RtMain::pump_boot", r.error());
            break;
        }

        if (!boot_config_latched) {
            if (const Ex<void> latched = hub.latch_boot_config(); !latched) {
                report("Hub::latch_boot_config", latched.error());
                return wiring_.exit.fail();
            }
        }
        if (session.state() == app::SessionState::Failed) {

            return wiring_.exit.fail();
        }
    }
    return {};
}

}
