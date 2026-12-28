// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/mlink_mt32_link.h"

#include "app/process_integration.h"

namespace mister::app {

bool MlinkMt32Link::listening() const {
    TASTY_SEAT_BODY(MlinkMt32Link);
    return proc::mlinkutil_listening();
}

bool MlinkMt32Link::sysex(const Mt32SysEx& message) {
    TASTY_SEAT_BODY(MlinkMt32Link);
    return proc::mlinkutil_sysex(message).has_value();
}

}
