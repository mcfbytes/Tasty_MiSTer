// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/seat.h"
#include "ui/document_request.h"
#include "ui/launch_slot.h"

namespace mister::ui {

struct DocumentLaunch : LaunchSlot<DocumentRequest> {
    TASTY_SEAT_RESIDENT(Ui);
    using Request = DocumentRequest;
};

}
