// SPDX-License-Identifier: GPL-3.0-or-later
#include "proto/rtc_image_at.h"

#include <chrono>
#include <cstdint>
#include <ctime>

#include "infra/prelude.h"
#include "infra/seat.h"
#include "os/local_time.h"
#include "proto/types.h"

namespace mister::proto {

namespace {

[[nodiscard]] PackedBcd bcd(int v) noexcept {
    return PackedBcd::of(static_cast<std::uint8_t>(v)).value_or(PackedBcd{});
}

}

RtcImage rtc_image_at(const os::ShiftedLocalTime& when) noexcept {
    TASTY_SEAT(Main);
    const std::chrono::sys_seconds shifted = when.at + (when.at - when.utc_fields_as_local);
    const std::tm& local = when.local;

    RtcImage image;
    image.stamp = static_cast<std::uint32_t>(
        static_cast<std::uint64_t>(shifted.time_since_epoch().count())
    );

    image.put(RtcField::Sec, bcd(local.tm_sec));
    image.put(RtcField::Min, bcd(local.tm_min));
    image.put(RtcField::Hour, bcd(local.tm_hour));
    image.put(RtcField::Mday, bcd(local.tm_mday));
    image.put(RtcField::Mon, bcd(local.tm_mon + 1));

    constexpr int kYearsPerCentury = 100;
    image.put(RtcField::Year, bcd(local.tm_year % kYearsPerCentury));
    image.put_binary(RtcField::Wday, static_cast<std::uint8_t>(local.tm_wday));
    image.put_binary(RtcField::Control, kRtcControl);
    return image;
}

}
