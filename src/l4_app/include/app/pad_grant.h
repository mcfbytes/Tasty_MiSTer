// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/block_grant.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/telemetry.h"
#include "proto/joy_bits.h"
#include "proto/link/pad_event_images.h"
#include "proto/link/ps2_pad_images.h"

namespace mister::app {

struct PadGrantBody {
    proto::JoystickWire wire{};
    bool keys = false;

    const proto::link::IPadEventImages* images = &proto::link::kPs2PadImages;

    [[nodiscard]] bool live() const noexcept { return true; }
};

struct PadGrant : BlockGrant<PadGrantBody> {};

static_assert(BlockGrantRecord<PadGrant>);
using PadGrantCell = xthread::Telemetry<PadGrant, SeatTag::Main>;

}
