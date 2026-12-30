// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "ui/sheet_move.h"

namespace mister::ui {

class IOptionsSurface;

struct OptionsLend {
    IOptionsSurface& desk;
    SheetMove sheet{};
};

}
