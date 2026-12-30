// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <type_traits>

#include "infra/run.h"
#include "proto/block_geometry.h"
#include "proto/block_rule.h"
#include "proto/build_generation.h"
#include "proto/door_gen.h"
#include "proto/run_gen.h"
#include "proto/slot_attributes.h"
#include "proto/types.h"

namespace mister::proto {

struct SlotDoor {

    enum class State : std::uint8_t {
        Empty,
        Vacant,
        Open,
        Held,
        Changing,
    };

    DoorGen gen{};
    RunGen run{};
    State state = State::Empty;
    ImageTag tag{};
    StorageSeq attach{};
    FileSize announced{};
    SlotAttributes attr{};
    BlockRule rule{};

    friend constexpr bool operator==(const SlotDoor&, const SlotDoor&) = default;
};

static_assert(std::is_trivially_copyable_v<SlotDoor>);

struct SlotFloor {
    DoorGen seen{};
    bool busy = false;
    BuildGeneration gone{};
    RunGen run{};
    FileSize read_run{};
};

static_assert(std::is_trivially_copyable_v<SlotFloor>);

[[nodiscard]] constexpr FileSize run_after(
    FileSize run,
    BlockSize block_size,
    infra::affine::Run<Lba> read
) noexcept {
    const FileSize end = block_size.image_bytes(read.end());
    return block_size.image_bytes(read.start) <= run && end > run ? end : run;
}

}
