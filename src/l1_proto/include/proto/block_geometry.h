// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "proto/types.h"

namespace mister::proto {

inline constexpr unsigned kBlockSlots = 16;
static_assert(kBlockSlots == BlockSlotMask::kBits, "the slot mask names every block slot");

constexpr bool SlotIndex::in_block_slots() const noexcept {
    return v < kBlockSlots;
}

inline constexpr std::uint32_t kBlockStagingBytes = 16384;

enum : std::uint32_t { kDefaultBlockBytes = 512 };

enum class WindowPolicy : std::uint8_t {
    Image,
    Extentless,
    Live,
};

struct BlockGeometry {
    BlockSize block_size{kDefaultBlockBytes};
    WindowPolicy policy = WindowPolicy::Image;
};

static_assert(SdStatParameter::of(SlotIndex{2}, true) == SdStatParameter{0x0004});
static_assert(SdStatParameter::of(SlotIndex{2}, false) == SdStatParameter{0x0084});
static_assert(SdStatParameter::of(SlotIndex{2}, false).read_only());
static_assert(SdStatParameter::of(SlotIndex{7}, true) == SdStatParameter{0x0080});
static_assert(SdStatParameter::of(SlotIndex{8}, true) == SdStatParameter{0x0100});
static_assert(SdStatParameter::of(SlotIndex{9}, false) == SdStatParameter{0x0280});
static_assert(SdStatParameter::of(SlotIndex{15}, false) == SdStatParameter{0x8080});

}
