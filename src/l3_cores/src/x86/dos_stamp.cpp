// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/x86/dos_stamp.h"

#include <algorithm>
#include <chrono>
#include <ctime>
#include <optional>

#include "os/local_time.h"

namespace mister::cores::x86 {

namespace {

constexpr int kEpochYear = 1900 + DosStamp::kTmYearBase;

[[nodiscard]] std::optional<std::tm> local_at(std::chrono::sys_seconds when) noexcept {
    return os::local_at(static_cast<std::time_t>(when.time_since_epoch().count()));
}

[[nodiscard]] DosStamp packed(const std::tm& local) noexcept {
    using Value = DosStamp::Field::Value;
    std::uint32_t word = 0;
    word = DosStamp::kSeconds.set(
        word,
        Value{static_cast<std::uint32_t>(local.tm_sec) / DosStamp::kSecondsStep}
    );
    word = DosStamp::kMinutes.set(word, Value{static_cast<std::uint32_t>(local.tm_min)});
    word = DosStamp::kHours.set(word, Value{static_cast<std::uint32_t>(local.tm_hour)});
    word = DosStamp::kDay.set(word, Value{static_cast<std::uint32_t>(local.tm_mday)});
    word = DosStamp::kMonth.set(word, Value{static_cast<std::uint32_t>(local.tm_mon + 1)});
    word = DosStamp::kYear.set(
        word,
        Value{static_cast<std::uint32_t>(local.tm_year - DosStamp::kTmYearBase)}
    );
    return DosStamp{word};
}

[[nodiscard]] int part(DosStamp stamp, DosStamp::Field field) noexcept {
    return static_cast<int>(field.get(stamp.v));
}

[[nodiscard]] std::optional<std::chrono::seconds> ahead_of_utc(
    std::chrono::sys_seconds when
) noexcept {
    const std::optional<std::tm> local = local_at(when);
    if (!local)
        return std::nullopt;
    return std::chrono::seconds{local->tm_gmtoff};
}

}

DosStamp DosStamp::of(std::chrono::sys_seconds when) noexcept {
    const std::optional<std::tm> local = local_at(when);
    return local ? packed(*local) : DosStamp{};
}

DosStamp DosStamp::clamped(std::chrono::sys_seconds when) noexcept {
    std::optional<std::tm> local = local_at(when);
    if (!local || local->tm_year < kTmYearBase)
        return kDosStampFirst;
    local->tm_year = std::min(local->tm_year, kTmYearLast);
    return packed(*local);
}

std::optional<std::chrono::sys_seconds> DosStamp::instant() const noexcept {
    using namespace std::chrono;
    if (part(*this, kDate) == 0)
        return std::nullopt;

    const year_month month = year{kEpochYear + part(*this, kYear)} / January
        + months{part(*this, kMonth) - 1};
    const sys_seconds wall = sys_days{month / 1}
        + days{part(*this, kDay) - 1}
        + hours{part(*this, kHours)}
        + minutes{part(*this, kMinutes)}
        + seconds{part(*this, kSeconds) * static_cast<int>(kSecondsStep)};

    const std::optional<seconds> near = ahead_of_utc(wall);
    if (!near)
        return std::nullopt;
    const std::optional<seconds> there = ahead_of_utc(wall - *near);
    if (!there)
        return std::nullopt;
    return wall - *there;
}

}
