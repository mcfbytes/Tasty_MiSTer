// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/indexed_array.h"
#include "infra/prelude.h"
#include "infra/seat_owner_io.h"
#include "infra/seat_owner_rt.h"
#include "infra/xthread/demand_status.h"
#include "proto/block_geometry.h"
#include "proto/slot_door.h"
#include "proto/types.h"

namespace mister::proto {

using SlotDoorCell = xthread::DemandStatus<SlotDoor, seat_owner::RT, SlotFloor, seat_owner::Io>;
using SlotDoorCells = infra::IndexedArray<SlotDoorCell, kBlockSlots, SlotIndex>;

}

namespace mister::infra::xthread {

extern template class DemandViewer<
    proto::SlotDoor,
    seat_owner::RT,
    proto::SlotFloor,
    seat_owner::Io>;
extern template class DemandServer<
    proto::SlotDoor,
    seat_owner::RT,
    proto::SlotFloor,
    seat_owner::Io>;
extern template class DemandStatus<
    proto::SlotDoor,
    seat_owner::RT,
    proto::SlotFloor,
    seat_owner::Io>;
}
