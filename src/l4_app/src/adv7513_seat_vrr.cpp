// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/adv7513_seat.h"

#include <algorithm>
#include <span>

#include "svc/video/adv7513_spare_packet.h"

namespace mister::app {

namespace {

[[nodiscard]] std::optional<svc::video::adv7513::SparePacket> vesa_spare_packet(
    const svc::video::VrrPackets& p
) noexcept {
    if (!p.vesa_spare)
        return std::nullopt;
    static_assert(svc::video::kVesaVrrBytes <= svc::video::adv7513::SparePacket::kMaxBytes);
    return svc::video::adv7513::SparePacket::of(*p.vesa_spare);
}

}

Adv7513Seat::Out Adv7513Seat::send_vrr(const svc::video::VrrPackets& packets) {
    TASTY_SEAT_BODY(Adv7513Seat);
    Out out{};
    if (!adv_ || !init_ok_)
        return out;

    svc::video::VrrPackets held = vrr_sent_.value_or(svc::video::VrrPackets{});
    if (vrr_sent_ && held == packets)
        return out;

    if (packets.freesync_spd != held.freesync_spd) {
        Ex<void> r{};
        if (packets.freesync_spd) {
            r = adv_->set_packet(
                svc::video::adv7513::kPacketMaskSpd,
                svc::video::adv7513::kPacketOffsetSpd,
                std::span<const std::uint8_t>(*packets.freesync_spd)
            );
        } else {
            r = adv_->spd_disable();
        }
        if (r) {
            held.freesync_spd = packets.freesync_spd;
        } else {
            out.error = r.error();
        }
    }
    if (packets.vesa_spare != held.vesa_spare) {
        if (auto r = svc::video::adv7513::send_spare(
                *adv_,
                svc::video::adv7513::SpareSlot::Vrr,
                vesa_spare_packet(packets)
            );
            r) {
            held.vesa_spare = packets.vesa_spare;
        } else {
            out.error = r.error();
        }
    }

    vrr_sent_ = held;
    return out;
}

}
