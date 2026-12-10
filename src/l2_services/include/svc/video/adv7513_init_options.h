// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "svc/video/adv7513_hdr_mode.h"

namespace mister::svc::video::adv7513 {

enum class HdmiRange : std::uint8_t { Full, Limited235, Limited255 };

[[nodiscard]] constexpr HdmiRange hdmi_range_of(std::uint8_t ini) noexcept {
    constexpr std::uint8_t kLimited235Bit = 1;
    constexpr std::uint8_t kLimited255Bit = 2;
    if ((ini & kLimited235Bit) != 0)
        return HdmiRange::Limited235;
    return (ini & kLimited255Bit) != 0 ? HdmiRange::Limited255 : HdmiRange::Full;
}

struct InitOptions {
    bool hdmi_game_mode = false;
    HdrMode hdr = HdrMode::Off;
    HdmiRange hdmi_limited = HdmiRange::Full;
    bool ypbpr = false;
    bool dvi_mode = false;
    bool hdmi_audio_96k = false;
    bool has_hdmi_int = false;

    [[nodiscard]] constexpr bool limited() const noexcept {
        return hdmi_limited != HdmiRange::Full;
    }
};

}
