// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/video/adv7513_spare_packet.h"

#include "svc/video/adv7513_bus.h"

namespace mister::svc::video::adv7513 {

[[nodiscard]] Ex<void> send_spare(
    Adv7513Bus& bus,
    SpareSlot slot,
    const std::optional<SparePacket>& packet
) {
    if (!packet)
        return bus.set_packet(spare_mask(slot), spare_first_reg(slot), std::nullopt);
    return bus.set_packet(spare_mask(slot), spare_first_reg(slot), packet->bytes());
}

}
