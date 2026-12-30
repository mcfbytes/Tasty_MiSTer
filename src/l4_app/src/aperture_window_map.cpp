// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/aperture_window_map.h"

#include "hal/fpga_memory.h"
#include "infra/prelude.h"

namespace mister::app {

template <class Owner>
Ex<hal::FpgaMemory> ApertureWindowMap<Owner>::map(const hal::ApertureRegion& r) const {
    TASTY_SEAT_BODY(SeatOwner);
    return hal::FpgaMemory::map_window(node_, r);
}

template class ApertureWindowMap<seat_owner::Main>;
template class ApertureWindowMap<seat_owner::Io>;
template class ApertureWindowMap<seat_owner::Ui>;

}
