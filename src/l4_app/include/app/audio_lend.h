// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/seat.h"

namespace mister::app {

class AudioPump;
class VideoStager;

struct AudioLend {
    TASTY_SEAT_RESIDENT(Ui);

    AudioPump& pump;
    VideoStager& wire;
};

}
