// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "svc/video/cec_types.h"

namespace mister::svc::video {

struct CecKnobs {
    bool enabled = false;
    bool sleep_with_display = false;
    bool wake_on_input = false;
    bool remote_keys = true;
    bool claim_at_boot = true;
    CecClock clock{};
    friend constexpr bool operator==(const CecKnobs&, const CecKnobs&) = default;
};

}
