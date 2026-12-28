// SPDX-License-Identifier: GPL-3.0-or-later
#include "nic_block.h"

#include <utility>

#include "hal/board_regions.h"
#include "hal/region_id.h"
#include "infra/prelude.h"

namespace mister::fw {

NicBlock::NicBlock(
    std::span<const hal::RegionDecl> regions,
    xthread::WakeRef<SeatTag::Nic> wake,
    SeatStops& stops,
    xthread::PauseLatch& pause,
    NicWires& wires,
    OpenVerdict& verdict
) noexcept
    : wires_{wires},
      pause_{pause} {
    const auto page = hal::BoardRegions::hps_region(regions, hal::RegionId::NicMailbox);
    if (!page)
        return;
    if (auto fds = stops.open(wake); !fds) {
        verdict.refuse("T-NIC: ParkFds::create", fds.error());
    } else {
        window_.emplace(*page);
        fds_.emplace(std::move(*fds));
    }
}

infra::OptRef<svc::NicControlInbox> NicBlock::inbox() noexcept {
    return window_ ? infra::OptRef<svc::NicControlInbox>{wires_.inbox_}
                   : infra::OptRef<svc::NicControlInbox>{};
}

void NicBlock::build_bridge() noexcept {
    if (bridge_ || !window_ || !fds_)
        return;
    bridge_.emplace(
        svc::NicBridge::Wiring{
            .inbox = wires_.inbox_,
            .window = *window_,
            .port = port_,
            .status = wires_.status_
        }
    );
}

std::optional<svc::NicMain> NicBlock::make_nic_main(const MainCx&) noexcept {
    if (!window_ || !bridge_ || !fds_)
        return std::nullopt;
    return std::optional<svc::NicMain>{std::in_place, *bridge_, std::move(*fds_), pause_};
}

}
