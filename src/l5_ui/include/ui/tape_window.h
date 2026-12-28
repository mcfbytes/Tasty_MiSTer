// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string>

#include "cores/load_notice.h"

namespace mister::ui {

[[nodiscard]] std::string tape_window_text(const cores::TapeProgress& tape);

}
