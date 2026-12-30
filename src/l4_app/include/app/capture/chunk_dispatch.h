// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <span>
#include <utility>

#include "app/capture/chunk_slot.h"
#include "infra/message_sum.h"

namespace mister::app::capture {

template <class S>
concept ChunkSink = requires(S& s, const ChunkSlot& m, std::span<const std::byte> stripe) {
    s.on(std::declval<const ChunkSlot::Open&>(), m.head, stripe);
    s.on(std::declval<const ChunkSlot::Data&>(), m.head, stripe);
    s.on(std::declval<const ChunkSlot::Close&>(), m.head, stripe);
    s.on(std::declval<const ChunkSlot::Refuse&>(), m.head, stripe);
    s.misrouted(m, stripe);
};

using ChunkRoutes = infra::AllRouted;

}
