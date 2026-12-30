// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <memory>

#include "device_block.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "latched_seats.h"
#include "mode_face.h"

namespace mister::app::launcher {
class ScanoutRelay;
}

namespace mister::fw {

struct BootParts;

class ModeFront {
    TASTY_SEAT_EXEMPT(boot);

public:
    virtual ~ModeFront() = default;
    [[nodiscard]] virtual DeviceBlock::Parts::Frontend device_front() noexcept = 0;
    [[nodiscard]] virtual infra::OptRef<app::launcher::ScanoutRelay> scanout() noexcept = 0;

    [[nodiscard]] virtual std::unique_ptr<LatchedSeats> seats(
        const BootParts& plat,
        DeviceBlock& device
    ) = 0;

    [[nodiscard]] virtual std::unique_ptr<ModeFace> face(
        const BootParts& plat,
        DeviceBlock& device,
        HdSeat hd
    ) = 0;
};

}
