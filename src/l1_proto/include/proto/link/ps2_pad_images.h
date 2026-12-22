// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "proto/link/key_store_codes.h"
#include "proto/link/pad_event.h"
#include "proto/link/pad_event_images.h"
#include "proto/ps2_frame.h"

namespace mister::proto::link {

class Ps2PadImages final : public IPadEventImages {
public:
    [[nodiscard]] std::optional<PadEvent> of(const Ps2Frame& f) const noexcept override {
        return PadEvent::of(f);
    }

    [[nodiscard]] KeyStoreCodes codes() const noexcept override { return KeyStoreCodes::Ps2; }
};

inline constexpr Ps2PadImages kPs2PadImages{};

}
