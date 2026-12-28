// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <span>

#include "hal/phys_region.h"
#include "hal/region_decl.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/xthread/park_fds.h"
#include "infra/xthread/pause_latch.h"
#include "infra/xthread/park_wake.h"
#include "main_cx.h"
#include "nic_wires.h"
#include "open_verdict.h"
#include "seat_stops.h"
#include "svc/nic_bridge.h"
#include "svc/nic_control.h"
#include "svc/nic_host_port.h"
#include "svc/nic_main.h"
#include "svc/nic_mapped_window.h"
#include "svc/nic_status.h"

namespace mister::fw {

class NicBlock {
    TASTY_SEAT_EXEMPT(boot);

public:
    NicBlock(
        std::span<const hal::RegionDecl> regions,
        xthread::WakeRef<SeatTag::Nic> wake,
        SeatStops& stops,
        xthread::PauseLatch& pause,
        NicWires& wires,
        OpenVerdict& verdict
    ) noexcept;
    NicBlock(const NicBlock&) = delete;
    NicBlock& operator=(const NicBlock&) = delete;

    [[nodiscard]] infra::OptRef<svc::NicControlInbox> inbox() noexcept;

    void build_bridge() noexcept;

    [[nodiscard]] std::optional<svc::NicMain> make_nic_main(const MainCx&) noexcept;

    NicWires& wires_;
    xthread::PauseLatch& pause_;
    svc::NicHostPort port_{};
    std::optional<svc::NicMappedWindow> window_;
    std::optional<xthread::SeatParkFds<SeatTag::Nic>> fds_;
    std::optional<svc::NicBridge> bridge_;
};

}
