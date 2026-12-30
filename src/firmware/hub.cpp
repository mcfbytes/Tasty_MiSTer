// SPDX-License-Identifier: GPL-3.0-or-later
#include "hub.h"

#include <memory>
#include <utility>

#include "app/recents/ui_write_lane.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "svc/config.h"
#include "svc/config_snapshot.h"

namespace mister::fw {

using namespace mister;

Ex<std::unique_ptr<Hub>> Hub::create(
    const BootParts& plat,
    app::IStopSignal& stop,
    SessionMode& mode
) {
    std::unique_ptr<Hub> hub{new Hub{plat, stop, mode}};
    if (auto v = hub->ground_.verdict.result(); !v)
        return std::unexpected(v.error());
    return hub;
}

Hub::Hub(const BootParts& plat, app::IStopSignal& stop, SessionMode& mode)
    : ground_{plat.rt_wake},
      wires_{plat, ground_, mode.wires(plat, ground_)},
      residents_{plat, ground_, wires_, stop, mode},
      threads_{
          plat.threads,
          plat.rt_evidence,
          ground_.wakes.main_wake,
          wires_.outcomes,
          ground_.wakes.quiescing,
          wires_.device.diag_log_,
          ground_.stops
      } {
    residents_.open(plat);

    SpinePark park = SpinePark::open(ground_);

    if (!ground_.verdict.ok())
        return;
    residents_.seat(plat);
    mains_.emplace(plat, MainCx{ground_, wires_}, residents_, std::move(park));

    process_main().serve_pauses(mains_->pause_seats());
}

Hub::~Hub() {
    threads_.stop_join_or_exit();

    const SeatScope main_as_main{SeatTag::Main};
    if (mains_)
        process_main().retire_lw_at_exit();
}

void Hub::land_ui_writes() noexcept {
    const SeatScope stands_in_for_io{SeatTag::Io};
    residents_.device.ui_writes().drain_on_caller();
}

Ex<void> Hub::latch_boot_config() noexcept {

    auto c = std::make_unique<svc::ConfigSnapshot>();
    if (wires_.device.config_cell_.sample_into(*c) == 0)
        c = std::make_unique<svc::ConfigSnapshot>();
    return latch_config(*c);
}

Ex<void> Hub::latch_config(const svc::ConfigSnapshot& c) noexcept {
    const infra::OptRef<LatchedSeats> seats = infra::opt_ref_of(residents_.latched_seats.get());
    mains_->latch(
        c,
        Mains::LatchTerms{
            .seats = seats,
            .ui = {.route = residents_.router, .replay = residents_.replay.status()},
            .verdict = ground_.verdict
        }
    );

    if (auto opened = ground_.verdict.result(); !opened)
        return opened;
    mains_->seat_latched(MainCx{ground_, wires_}, seats);

    process_main().serve_pauses(mains_->pause_seats());
    return {};
}

}
