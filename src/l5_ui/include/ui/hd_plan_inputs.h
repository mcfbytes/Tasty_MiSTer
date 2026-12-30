// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "ui/build_env.h"
#include "ui/page_arg.h"
#include "ui/page_id.h"
#include "ui/place_facts.h"
#include "ui/types.h"

namespace mister::ui {

class CoreCellMirror;
struct PageCall;

struct HdPlanInputs final {
    TASTY_SEAT_RESIDENT(Ui);
    PageCall& at;
    BuildEnv env;
    PageArg arg;
    PageId classic;
    bool front_end;

    infra::OptRef<const CoreCellMirror> mirror{};

    PlaceFacts facts{};
};

}
