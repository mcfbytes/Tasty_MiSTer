// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "cores/core_folders.h"
#include "cores/held_saves.h"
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

    std::optional<HeldSaves> held_saves{HeldSaves{}};

    bool rows_refused = false;

    void forget_boot() noexcept {
        TASTY_SEAT_BODY(LoaderMemo);
        last_boot.clear();
        held_saves.reset();
    }

    void hold(const HeldSaves& saves) noexcept {
        TASTY_SEAT_BODY(LoaderMemo);
        if (!rows_refused)
            held_saves = saves;
    }

    void refuse_rows() noexcept {
        TASTY_SEAT_BODY(LoaderMemo);
        rows_refused = true;
        held_saves.reset();
    }

    void refuse_boot() noexcept {
        TASTY_SEAT_BODY(LoaderMemo);
        last_boot.clear();
        refuse_rows();
    }
};

}
