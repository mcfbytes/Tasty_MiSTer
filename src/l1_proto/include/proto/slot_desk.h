// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <optional>

#include "infra/indexed_array.h"
#include "infra/niche.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "infra/xthread/wake_flag.h"
#include "os/deadline.h"
#include "os/raw_monotonic_clock.h"
#include "proto/block_geometry.h"
#include "proto/build_generation.h"
#include "proto/run_gen.h"
#include "proto/slot_door.h"
#include "proto/slot_door_cell.h"
#include "proto/types.h"

namespace mister::proto {

class SlotDesk {
    TASTY_SEAT_RESIDENT(RT);

public:
    static constexpr std::chrono::milliseconds kBound{150};

    SlotDesk(SlotDoorCells& cells, xthread::WakeFlag::Kicker io_wake) noexcept;
    SlotDesk(const SlotDesk&) = delete;
    SlotDesk& operator=(const SlotDesk&) = delete;

    void bind(BuildGeneration session) noexcept;

    [[nodiscard]] bool bound() const noexcept { return session_.built(); }

    [[nodiscard]] bool quiet(BlockSlotMask slots, os::RawMonotonicClock::time_point now) noexcept;

    void show(SlotIndex slot, SlotDoor door) noexcept;

    void shown() noexcept;

    void clear_all() noexcept;

    void note_move(SlotIndex slot, os::RawMonotonicClock::time_point now) noexcept;

    void start_run(SlotIndex slot) noexcept;

    [[nodiscard]] std::optional<FileSize> read_run(SlotIndex slot) noexcept;

    [[nodiscard]] infra::Tally expiries() const noexcept { return expiries_; }

    [[nodiscard]] infra::Tally open_moves() const noexcept { return open_moves_; }

private:
    struct Place {
        SlotDoorCell::Viewer end{};
        SlotDoor door{};
        RunGen run{};
        SlotFloor floor{};
        infra::Niche<os::Deadline> due{};
    };

    void shut_(Place& p, os::RawMonotonicClock::time_point now) noexcept;

    [[nodiscard]] bool idle_(Place& p, os::RawMonotonicClock::time_point now) noexcept;
    static void look_(Place& p) noexcept;
    static void publish_(Place& p, const SlotDoor& door) noexcept;

    infra::IndexedArray<Place, kBlockSlots, SlotIndex> places_{};
    xthread::WakeFlag::Kicker io_wake_;
    BuildGeneration session_{};
    BlockSlotMask asked_{};
    infra::Tally expiries_{};
    infra::Tally open_moves_{};
};

}
