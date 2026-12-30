// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "proto/disk_address.h"
#include "proto/types.h"

namespace mister::cores::ide {

struct CddaPort {
    proto::ReplyMask request{};
    proto::DiskAddress at{};
};

}
