// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstdint>
#include <string_view>

#include "svc/config/setting_id.h"

namespace mister::svc {

struct SafeAssignment {
    SettingId id = SettingId::kCount;
    std::string_view text{};
};

inline constexpr auto kSafePicture = std::to_array<SafeAssignment>({
    {SettingId::VideoMode, "0"},
    {SettingId::VideoModePal, ""},
    {SettingId::VideoModeNtsc, ""},
    {SettingId::VsyncAdjust, "0"},
    {SettingId::VrrMode, "0"},
    {SettingId::Hdr, "0"},
    {SettingId::HdmiGameMode, "0"},
    {SettingId::HdmiLimited, "0"},
});

struct SafeAnalogSet {
    std::string_view forced_scandoubler{};
    std::string_view composite_sync{};
};

inline constexpr auto kSafeAnalogSets = std::to_array<SafeAnalogSet>({
    {"0", "0"},
    {"1", "0"},
    {"0", "1"},
    {"1", "1"},
});

class SafeAnalogStep {
public:
    constexpr SafeAnalogStep() noexcept = default;

    [[nodiscard]] constexpr SafeAnalogStep next() const noexcept {
        SafeAnalogStep s;
        s.v = static_cast<std::uint8_t>(v % kSafeAnalogSets.size() + 1u);
        return s;
    }

    [[nodiscard]] constexpr bool none() const noexcept { return v == 0; }

    [[nodiscard]] constexpr const SafeAnalogSet& analog_set() const noexcept {
        return kSafeAnalogSets[v - 1u];
    }

    friend constexpr bool operator==(SafeAnalogStep, SafeAnalogStep) = default;

private:
    std::uint8_t v = 0;
};

}
