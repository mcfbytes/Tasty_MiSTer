// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/opt_ref.h"

namespace mister::app {
class DiskRelays;
class SaveStateAttach;
}

namespace mister::app {
class DocReadLane;
}

namespace mister::app::recents {
class UiWriteLane;
}

namespace mister::fw {

struct IoRiders {
    infra::OptRef<app::SaveStateAttach> save_states;
    app::recents::UiWriteLane& ui_writes;
    app::DocReadLane& doc_reads;
    app::DiskRelays& disk_relays;
};

}
