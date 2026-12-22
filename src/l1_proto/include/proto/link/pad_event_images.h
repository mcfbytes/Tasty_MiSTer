// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "proto/link/key_store_codes.h"
#include "proto/link/pad_event.h"
#include "proto/ps2_frame.h"

namespace mister::proto::link {

class IPadEventImages {
public:
    virtual ~IPadEventImages() = default;

    [[nodiscard]] virtual std::optional<PadEvent> of(const Ps2Frame& f) const noexcept = 0;

    [[nodiscard]] virtual KeyStoreCodes codes() const noexcept = 0;
};

}
