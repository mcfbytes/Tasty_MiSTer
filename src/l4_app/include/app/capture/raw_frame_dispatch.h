// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <span>
#include <utility>

#include "app/capture/raw_frame_slot.h"
#include "infra/message_sum.h"

namespace mister::app::capture {

template <class S>
concept RawFrameSink = requires(S& s, const RawFrameSlot& m, std::span<const std::byte> stripe) {
    s.on(std::declval<const RawFrameSlot::Open&>(), m.head, stripe);
    s.on(std::declval<const RawFrameSlot::Frame&>(), m.head, stripe);
    s.on(std::declval<const RawFrameSlot::Close&>(), m.head, stripe);
    s.misrouted(m, stripe);
};

using RawFrameRoutes = infra::AllRouted;

}
