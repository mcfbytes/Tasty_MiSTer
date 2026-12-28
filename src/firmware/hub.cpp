// SPDX-License-Identifier: GPL-3.0-or-later
#include "hub.h"

#include <memory>
#include <utility>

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

    residents_.device.serve_pauses(mains_->pause_seats());
}

Hub::~Hub() {
    threads_.stop_join_or_exit();

    const SeatScope main_as_main{SeatTag::Main};
    const DeviceBlock::Parts p = residents_.device.parts();
    p.session.owner.retire_lw_at_exit();
}

Ex<void> Hub::latch_boot_config() noexcept {
    const DeviceBlock::Parts p = residents_.device.parts();

    auto c = std::make_unique<svc::ConfigSnapshot>();
    if (p.cells.config.sample_into(*c) == 0)
        c = std::make_unique<svc::ConfigSnapshot>();
    return latch_config(*c);
}

Ex<void> Hub::latch_config(const svc::ConfigSnapshot& c) noexcept {

    residents_.latch(c);
    if (auto opened = ground_.verdict.result(); !opened)
        return opened;
    const MainCx cx{ground_, wires_};
    mains_->latch(cx, residents_);

    residents_.device.serve_pauses(mains_->pause_seats());
    return {};
}

}
