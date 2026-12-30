// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/park_wake.h"
#include "infra/xthread/wake_flag.h"
#include "proto/slot_desk.h"
#include "proto/slot_door_cell.h"
#include "proto/slot_floors.h"

namespace mister::proto {

class SlotDoors {
    TASTY_SEAT_MEDIATOR(RT, Io);

public:
    explicit SlotDoors(
        xthread::WakeRef<SeatTag::Io> io_wake,
        infra::OptRef<xthread::WakeFlag> activity = {}
    ) noexcept;
    SlotDoors(const SlotDoors&) = delete;
    SlotDoors& operator=(const SlotDoors&) = delete;

    [[nodiscard]] SlotDesk& desk() noexcept { return desk_; }

    [[nodiscard]] SlotFloors& floors() noexcept { return floors_; }

private:
    SlotDoorCells cells_{};
    SlotDesk desk_;
    SlotFloors floors_;
};

}
