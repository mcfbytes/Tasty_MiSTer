// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/rtc_cadence.h"

#include "os/local_time.h"
#include "proto/rtc_image.h"
#include "proto/rtc_image_at.h"

namespace mister::app {

void RtcCadence::arm(std::chrono::seconds period, os::ZoneReading zone) noexcept {
    TASTY_SEAT_BODY(RtcCadence);
    period_ = period;
    zone_ = zone;
    next_ = os::Deadline::immediate();
}

void RtcCadence::disarm() noexcept {
    TASTY_SEAT_BODY(RtcCadence);
    period_ = std::chrono::seconds{};
}

void RtcCadence::restart() noexcept {
    TASTY_SEAT_BODY(RtcCadence);
    next_ = os::Deadline::immediate();
}

std::optional<proto::LinkOp::SendRtc> RtcCadence::due(
    std::chrono::system_clock::time_point wall
) const noexcept {
    TASTY_SEAT_BODY(RtcCadence);
    if (period_ == std::chrono::seconds{} || !next_.expired(clock_))
        return std::nullopt;

    const auto reading = os::shifted_local_time(std::chrono::system_clock::to_time_t(wall), zone_);
    if (!reading)
        return std::nullopt;
    return proto::LinkOp::SendRtc{.image = proto::rtc_image_at(*reading)};
}

void RtcCadence::sent() noexcept {
    TASTY_SEAT_BODY(RtcCadence);
    next_ = os::Deadline::in(clock_, period_);
}

}
