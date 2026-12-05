// SPDX-License-Identifier: GPL-3.0-or-later
#include "boards/agilex5/agilex5_ocram_platform.h"

namespace mister::boards::agilex5 {

bool OcramPlatform::f2h_bridge_released() const {
    TASTY_SEAT_BODY(OcramPlatform);
    const Bridges::Custody custody = bridges_.custody();
    return custody == Bridges::Custody::Loaded || custody == Bridges::Custody::Entered;
}

void OcramPlatform::prepare_for_host_stores() {
    TASTY_SEAT_BODY(OcramPlatform);
}

Ex<bool> OcramPlatform::inherited_entry_on_record() const {
    TASTY_SEAT_BODY(OcramPlatform);
    return bridges_.inherited_entry_on_record();
}

}
