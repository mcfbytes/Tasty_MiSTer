// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "app/input/capture_arm.h"
#include "infra/fixed_str.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/telemetry.h"
#include "svc/input/device_identity.h"
#include "svc/types.h"

namespace mister::app::input {

inline constexpr std::size_t kCaptureIdCap = 128;

struct CaptureHit {
    CaptureToken token{};
    std::uint32_t unique_hash = 0;
    svc::KeyHash key{};
    svc::EvdevCode code{};
    svc::DeviceSlot device_ordinal{};
    bool mod = false;
    bool unique_filenames = false;
    bool id_clipped = false;
    svc::Vid vid{};
    svc::Pid pid{};
    FixedStr<kCaptureIdCap, StrFit::Clip> id{};

    [[nodiscard]] svc::input::DeviceIdentity identity() const {
        svc::input::DeviceIdentity out{};
        out.vid = vid;
        out.pid = pid;
        out.id = std::string(id.view());
        out.unique_hash = unique_hash;
        out.unique_filenames = unique_filenames;
        return out;
    }
};

using CaptureHitCell = xthread::Telemetry<CaptureHit, SeatTag::Input>;

}
