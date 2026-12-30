// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "svc/disc/q_control.h"
#include "svc/msf.h"
#include "svc/types.h"

namespace mister::cores::mac {

enum class MacCdAudio : std::uint8_t { Playing = 0x00, Paused = 0x01, Ended = 0x03, Idle = 0x05 };

struct MacCdPosition {
    MacCdAudio audio = MacCdAudio::Idle;
    svc::disc::QControl control = svc::disc::QControl::kData;
    svc::TrackNumber track{1};
    svc::Msf absolute{};
    svc::Msf relative{};
};

}
