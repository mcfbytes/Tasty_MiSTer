// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>
#include <ctime>
#include <optional>

#include "infra/error.h"
#include "infra/fixed_str.h"
#include "infra/prelude.h"

namespace mister::os {

[[nodiscard]] std::optional<std::tm> local_now() noexcept;

[[nodiscard]] std::optional<std::tm> local_at(std::time_t at) noexcept;

enum class ClockForm : std::uint8_t {
    DateDashTime,
    DateUnderscoreTime,
    MonthDayWeekdayTime,
    HourMinute,
};
using ClockText = infra::FixedStr<24, infra::StrFit::Reject>;
[[nodiscard]] ClockText clock_text(const std::tm& local, ClockForm form) noexcept;

enum class ZoneReading : std::uint8_t { Standard, InForce };

struct ShiftedLocalTime {
    std::chrono::sys_seconds at{};
    std::tm local{};
    std::chrono::sys_seconds utc_fields_as_local{};
};

[[nodiscard]] Ex<ShiftedLocalTime> shifted_local_time(std::time_t at, ZoneReading reading) noexcept;

void reload_zone() noexcept;

}
