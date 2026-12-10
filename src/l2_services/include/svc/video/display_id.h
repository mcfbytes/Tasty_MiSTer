// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "svc/video/edid_maker_id.h"

namespace mister::svc::video {

struct DisplayId {
    std::optional<EdidMakerId> maker{};
    friend constexpr bool operator==(const DisplayId&, const DisplayId&) = default;
};

}
