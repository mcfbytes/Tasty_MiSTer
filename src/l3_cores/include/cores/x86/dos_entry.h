// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string>

#include "cores/x86/dos_name83.h"

namespace mister::cores::x86 {

struct DosEntry {
    std::string host{};
    Name83 dos{};
};

}
