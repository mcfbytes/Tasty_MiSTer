// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <memory>
#include <optional>

#include "app/board_ops.h"
#include "app/cmd_fifo.h"
#include "app/cmd_router.h"
#include "app/game_id_pump.h"
#include "app/screenshot_pump.h"
#include "boot_parts.h"
#include "device_block.h"
#include "diag_main.h"
#include "diag_sampler.h"
#include "ground.h"
#include "host_vitals_probe.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "infra/xthread/park_fds.h"
#include "latched_seats.h"
#include "main_cx.h"
#include "process_main.h"
#include "recorder_block.h"
#include "replay_block.h"
#include "session_mode.h"
#include "ui_main.h"
#include "wires.h"
#include "zone_follow.h"
#include "zone_watch.h"

namespace mister::fw {

struct Residents {
    TASTY_SEAT_EXEMPT(boot);

    Residents(
        const BootParts& plat,
        Ground& g,
        Wires& w,
        app::IStopSignal& stop,
        SessionMode& mode
    ) noexcept;

    void open(const BootParts& plat) noexcept;

    void seat(const BootParts& plat) noexcept;

    [[nodiscard]] std::optional<ProcessMain> make_process_main(
        const MainCx& cx,
        xthread::SeatParkFds<SeatTag::Main> fds
    ) noexcept;
    [[nodiscard]] std::optional<DiagMain> make_diag_main(
        const MainCx& cx,
        xthread::SeatParkFds<SeatTag::Diag> fds
    ) noexcept;
    [[nodiscard]] std::optional<UiMain> make_ui_main(
        const MainCx& cx,
        xthread::SeatParkFds<SeatTag::Ui> fds
    ) noexcept;

    std::unique_ptr<SessionMode::Front> front;
    DeviceBlock device;

    std::unique_ptr<LatchedSeats> latched_seats;
    std::unique_ptr<SessionMode::Face> face;
    const SessionMode::Face::Parts face_parts;
    app::ScreenshotPump shots;
    app::GameIdPump game_id;
    ReplayBlock replay;
    RecorderBlock rec;
    std::unique_ptr<SessionMode::Tail> tail;
    app::CmdRouter router;
    std::optional<app::CmdFifo> fifo;

    ZoneWatch zone_watch;
    ZoneFollow zone_follow;
    HostVitalsProbe host_vitals;
    DiagSampler diag_sampler;

private:
    [[nodiscard]] DiagSampler::Sources sources_(const BootParts& plat, const Wires& w) noexcept;
};

}
