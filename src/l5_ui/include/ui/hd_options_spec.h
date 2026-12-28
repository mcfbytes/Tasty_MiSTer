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

class CoreCellMirror;
class HdFocusMemory;
class SavedBaseline;
struct CoreVerbs;

struct HdOptionsSpec {
    TASTY_SEAT_RESIDENT(Ui);
    std::span<const cores::FileSlot> slots;
    const CoreVerbs& verbs;
    PlaceFacts facts;
    HdFocusMemory& memory;

    const SavedBaseline& baseline;

    bool offers_overrides = false;

    infra::OptRef<const CoreCellMirror> mirror{};

    infra::PathText manual{};
};

}
