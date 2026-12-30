// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "infra/indexed_array.h"
#include "proto/block_geometry.h"
#include "proto/block_rule.h"
#include "proto/types.h"

namespace mister::proto {

enum class SlotServer : std::uint8_t { Session, CoreBlock, CoreDescriptor, kCount };

struct SlotServing {
    SlotServer server = SlotServer::Session;
    BlockRule rule{};
};

using SlotServings = infra::IndexedArray<SlotServing, kBlockSlots, SlotIndex>;

[[nodiscard]] inline SlotServer slot_server_of(
    const SlotServings& servings,
    SlotIndex slot
) noexcept {
    return slot.v < kBlockSlots ? servings[slot].server : SlotServer::Session;
}

[[nodiscard]] inline BlockRule block_rule_of(
    const SlotServings& servings,
    SlotIndex slot
) noexcept {
    return slot.v < kBlockSlots ? servings[slot].rule : BlockRule{};
}

}
