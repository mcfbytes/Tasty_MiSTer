// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/file_intern.h"
#include "infra/error.h"

namespace mister::app {

struct RefusedFile {
    Error why{};
    FileIntern file{};
};

}
