// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/api/api_main.h"

namespace mister::app::api {

void ApiMain::start() noexcept {
    TASTY_SEAT_BODY(ApiMain);
    loop_();
}

}
