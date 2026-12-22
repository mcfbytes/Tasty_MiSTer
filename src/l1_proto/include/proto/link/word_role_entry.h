// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "hal/types.h"
#include "proto/word_role.h"

namespace mister::proto::link {

struct WordRoleEntry {
    WordRole role{};
    WordDir dir = WordDir::Read;
    hal::LwOffset at{};
};

}
