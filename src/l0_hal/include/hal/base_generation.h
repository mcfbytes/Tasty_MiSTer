// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>

#include "hal/hps_io_hash.h"
#include "os/types.h"

namespace mister::hal {

struct BaseGeneration {
    std::string_view quartus_build;
    os::SeekOffset hash_at;
    HpsIoHash hps_io;
};

}
