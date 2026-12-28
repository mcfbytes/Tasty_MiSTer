// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/prelude.h"
#include "os/local_time.h"
#include "proto/rtc_image.h"

namespace mister::proto {

[[nodiscard]] RtcImage rtc_image_at(const os::ShiftedLocalTime& when) noexcept;

}
