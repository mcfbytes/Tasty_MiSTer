// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "infra/indexed_array.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/run.h"
#include "infra/seat.h"
#include "infra/xthread/wake_flag.h"
#include "proto/block_geometry.h"
#include "proto/build_generation.h"
#include "proto/run_gen.h"
#include "proto/slot_door.h"
#include "proto/slot_door_cell.h"
#include "proto/types.h"

namespace mister::proto {

class SlotFloors {
    TASTY_SEAT_RESIDENT(Io);

public:
    enum class Use : std::uint8_t { None, Read, Write };

    SlotFloors(SlotDoorCells& cells, infra::OptRef<xthread::WakeFlag> activity) noexcept;
    SlotFloors(const SlotFloors&) = delete;
    SlotFloors& operator=(const SlotFloors&) = delete;

    [[nodiscard]] bool enter(BuildGeneration session) noexcept;

    void leave() noexcept;

    void look() noexcept;

    [[nodiscard]] const SlotDoor& door(SlotIndex slot) const noexcept { return places_[slot].door; }

    void begin(SlotIndex slot, Use use) noexcept;

    void end(SlotIndex slot) noexcept;

    void note_read(
        SlotIndex slot,
        RunGen taken,
        BlockSize block_size,
        infra::affine::Run<Lba> read
    ) noexcept;

    [[nodiscard]] bool write_open() const noexcept;

    [[nodiscard]] bool answer_owed() const noexcept;

private:
    struct Place {
        SlotDoorCell::Server end{};
        SlotDoor door{};
        SlotFloor floor{};
        Use use = Use::None;
    };

    infra::IndexedArray<Place, kBlockSlots, SlotIndex> places_{};
    infra::OptRef<xthread::WakeFlag> activity_;
    BuildGeneration session_{};
    BuildGeneration left_{};
};

}
