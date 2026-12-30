// SPDX-License-Identifier: GPL-3.0-or-later
#include "menu_seats.h"

#include <cstdio>

#include "boot_parts.h"
#include "ground.h"
#include "latched_mains.h"
#include "menu_wires.h"

namespace mister::fw {

MenuSeats::MenuSeats(
    const BootParts& plat,
    const DeviceBlock::Parts& parts,
    OpenVerdict& verdict,
    MenuWires& wires,
    bool composed
)
    : composed_{composed},
      launcher_{
          wires.launcher,
          parts.ground.wakes.launcher_wake,
          parts.ground.stops,
          parts.wires.clock
      },
      connect_{
          plat.connect,
          wires.connect,
          parts.ground.wakes.connect_wake,
          parts.ground.stops,
          parts.wires.bt_idle,
          parts.wires.clock,
          verdict
      },
      hd_{plat,
          parts.wires.clock,
          wires.hd,
          parts.ground.wakes.hd_wake,
          parts.ground.stops,
          verdict},
      api_{ApiBlock::Wiring{
          .paths = plat.api,
          .wires = wires.api,
          .api_wake = parts.ground.wakes.api_wake,
          .stops = parts.ground.stops,
          .vfs = plat.vfs,
          .slots = parts.wires.slot_occupancy,
          .menu = wires.ui_pages,
          .timing = plat.round_timer.cell(),
          .stats = plat.stats,
          .clock = parts.wires.clock
      }} {}

void MenuSeats::open(OpenVerdict& verdict) noexcept {
    if (composed_)
        launcher_.open(verdict);
}

void MenuSeats::choose_launcher(bool chosen) noexcept {
    if (!chosen)
        return;
    if (!composed_) {
        std::fprintf(
            stderr,
            "mister: main= names a launcher, but this board's scaler-out is not "
            "one a launcher composes: no T-LAUNCHER\n"
        );
        return;
    }
    launcher_.latch();
}

void MenuSeats::latch(const svc::ConfigSnapshot& boot, OpenVerdict& verdict) noexcept {
    hd_.latch(boot);
    connect_.latch();
    if (boot.api())
        api_.open(verdict);
}

LatchedMains MenuSeats::mains(const MainCx& cx) noexcept {
    return LatchedMains{
        .launcher = launcher_.make_main(cx),
        .hd = hd_.make_main(cx),
        .connect = connect_.make_main(cx),
        .api = api_.make_main(cx)
    };
}

}
