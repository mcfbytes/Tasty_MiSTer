// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/types.h"
#include "app/ui_request.h"

namespace mister::app {

struct ContentOwed {
    UiRequest::Kind which{};
    CorrelationTag tag{};
};

}
