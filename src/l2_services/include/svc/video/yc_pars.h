// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

#include "hal/types.h"

namespace mister::svc::video {

struct VideoSample;

enum class NtscMode : std::uint8_t { Ntsc = 0, Pal60 = 1, PalM = 2 };

[[nodiscard]] constexpr NtscMode ntsc_mode_of(std::uint8_t ini) noexcept {
    const auto mode = static_cast<NtscMode>(ini);
    return mode == NtscMode::Pal60 || mode == NtscMode::PalM ? mode : NtscMode::Ntsc;
}

enum class YcOutput : std::uint8_t { Off, SVideo, Composite, SubcarrierOnly };

inline constexpr std::size_t kYcWords = 7;

struct YcPars {
    std::optional<std::array<hal::LinkWord, kYcWords>> words{};
    friend constexpr bool operator==(const YcPars&, const YcPars&) = default;
};

[[nodiscard]] YcPars yc_pars(const VideoSample& s, YcOutput out, NtscMode mode) noexcept;

}
