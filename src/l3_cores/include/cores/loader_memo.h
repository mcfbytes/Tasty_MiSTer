// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "cores/core_folders.h"
#include "infra/fixed_str.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "proto/types.h"
#include "svc/slot_path.h"

namespace mister::cores {

struct LoaderMemo {
    TASTY_SEAT_RESIDENT(Main);

    FixedStr<svc::kSlotPathCap, StrFit::Reject> last_boot{};

    proto::FileSize first_cart{};

    FixedStr<svc::kSlotPathCap, StrFit::Reject> pak_image{};
    FolderName pak_folder{};
};

}
