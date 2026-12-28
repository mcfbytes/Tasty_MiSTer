// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string>

#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "proto/types.h"

namespace mister::proto {
class ItemTable;
}

namespace mister::ui {

struct PageContext;

struct HdOptionsSession {
    TASTY_SEAT_RESIDENT(Ui);
    infra::OptRef<const proto::ItemTable> table{};
    infra::OptRef<PageContext> ctx{};
    std::string core;
    proto::BindGeneration conf_gen{};
};

}
