// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <memory>
#include <optional>

#include "app/launcher/scanout_relay.h"
#include "device_block.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "latched_seats.h"
#include "launcher_block.h"
#include "mode_face.h"
#include "mode_front.h"
#include "os/process_title.h"

namespace mister::fw {

struct BootParts;
struct Ground;
struct MenuWires;

class MenuFront final : public ModeFront {
    TASTY_SEAT_EXEMPT(boot);

public:
    MenuFront(
        const BootParts& plat,
        std::optional<os::ProcessTitle> title,
        Ground& ground,
        MenuWires& wires
    );

    [[nodiscard]] DeviceBlock::Parts::Frontend device_front() noexcept override;
    [[nodiscard]] infra::OptRef<app::launcher::ScanoutRelay> scanout() noexcept override;
    [[nodiscard]] std::unique_ptr<LatchedSeats> seats(
        const BootParts& plat,
        DeviceBlock& device
    ) override;
    [[nodiscard]] std::unique_ptr<ModeFace> face(
        const BootParts& plat,
        DeviceBlock& device,
        HdSeat hd
    ) override;

private:
    LauncherBlock launcher_;
    std::optional<os::ProcessTitle> title_;
    bool composed_;
    MenuWires& wires_;
};

}
