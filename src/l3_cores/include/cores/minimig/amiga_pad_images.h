// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "proto/link/key_store_codes.h"
#include "proto/link/pad_event.h"
#include "proto/link/pad_event_images.h"
#include "proto/ps2_frame.h"

namespace mister::cores::minimig {

class AmigaPadImages final : public proto::link::IPadEventImages {
public:
    [[nodiscard]] std::optional<proto::link::PadEvent> of(
        const proto::Ps2Frame& f
    ) const noexcept override;

    [[nodiscard]] proto::link::KeyStoreCodes codes() const noexcept override {
        return proto::link::KeyStoreCodes::NativeKeycode;
    }
};

inline constexpr AmigaPadImages kAmigaPadImages{};

}
