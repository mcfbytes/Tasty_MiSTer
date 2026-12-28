// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "cores/core_folders.h"

namespace mister::proto::link {
class CoreSession;
}

namespace mister::cores {

struct CoreAdopt {
    proto::link::CoreSession& session;

    bool declares_turbo = false;

    CoreFolders folders{};
};

}
