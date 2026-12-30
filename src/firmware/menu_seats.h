// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "api_block.h"
#include "connect_block.h"
#include "device_block.h"
#include "hd_osd_block.h"
#include "infra/seat.h"
#include "latched_seats.h"
#include "launcher_seat.h"

namespace mister::fw {

struct BootParts;
struct MenuWires;

class MenuSeats final : public LatchedSeats {
    TASTY_SEAT_EXEMPT(boot);

public:
    MenuSeats(
        const BootParts& plat,
        const DeviceBlock::Parts& parts,
        OpenVerdict& verdict,
        MenuWires& wires,
        bool composed
    );

    void open(OpenVerdict& verdict) noexcept override;

    [[nodiscard]] HdSeat hd_seat() const noexcept override { return hd_.seat(); }

    void choose_launcher(bool chosen) noexcept override;
    void latch(const svc::ConfigSnapshot& boot, OpenVerdict& verdict) noexcept override;
    [[nodiscard]] LatchedMains mains(const MainCx& cx) noexcept override;

private:
    const bool composed_;
    LauncherSeat launcher_;
    ConnectBlock connect_;
    HdOsdBlock hd_;
    ApiBlock api_;
};

}
