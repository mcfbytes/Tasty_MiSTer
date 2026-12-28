// SPDX-License-Identifier: GPL-3.0-or-later
#include "os/local_time.h"

#include <array>
#include <cerrno>
#include <cstddef>
#include <string_view>

namespace mister::os {

namespace {

[[nodiscard]] std::chrono::sys_seconds instant(std::time_t at) noexcept {
    return std::chrono::sys_seconds{std::chrono::seconds{at}};
}

}

std::optional<std::tm> local_now() noexcept {
    const std::time_t now = std::time(nullptr);
    if (now == -1)
        return std::nullopt;
    return local_at(now);
}

std::optional<std::tm> local_at(std::time_t at) noexcept {
    std::tm local{};
    if (::localtime_r(&at, &local) == nullptr)
        return std::nullopt;
    return local;
}

ClockText clock_text(const std::tm& local, ClockForm form) noexcept {
    std::array<char, ClockText::kBufSize> text{};
    std::size_t length = 0;
    switch (form) {
        case ClockForm::DateDashTime:
            length = std::strftime(text.data(), text.size(), "%Y%m%d-%H%M%S", &local);
            break;
        case ClockForm::DateUnderscoreTime:
            length = std::strftime(text.data(), text.size(), "%Y%m%d_%H%M%S", &local);
            break;
        case ClockForm::MonthDayWeekdayTime:

            length = std::strftime(text.data(), text.size(), "%b %d %a%H:%M:%S", &local);
            break;
        case ClockForm::HourMinute:
            length = std::strftime(text.data(), text.size(), "%H:%M", &local);
            break;
    }

    ClockText out;
    (void)out.assign(std::string_view{text.data(), length});
    return out;
}

[[nodiscard]] Ex<ShiftedLocalTime> shifted_local_time(
    std::time_t at,
    ZoneReading reading
) noexcept {
    ShiftedLocalTime out{.at = instant(at)};
    if (::localtime_r(&at, &out.local) == nullptr)
        return std::unexpected(infra::errno_error(Errc::os, ERR_SITE(), errno));
    std::tm utc{};
    if (::gmtime_r(&at, &utc) == nullptr)
        return std::unexpected(infra::errno_error(Errc::os, ERR_SITE(), errno));

    if (reading == ZoneReading::InForce)
        utc.tm_isdst = -1;
    const std::time_t utc_as_local = std::mktime(&utc);
    if (utc_as_local == -1)
        return std::unexpected(infra::errno_error(Errc::os, ERR_SITE(), errno));
    out.utc_fields_as_local = instant(utc_as_local);
    return out;
}

void reload_zone() noexcept {
    ::tzset();
}

}
