// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <span>

#include "infra/opt_ref.h"
#include "infra/path_text.h"
#include "infra/seat.h"
#include "ui/place_facts.h"

namespace mister::cores {
struct FileSlot;
}

namespace mister::ui {

struct HdOptionsSpec {
    TASTY_SEAT_RESIDENT(Ui);
    std::span<const cores::FileSlot> slots;
    PlaceFacts facts;

    bool offers_overrides = false;

    infra::PathText manual{};
};

}
