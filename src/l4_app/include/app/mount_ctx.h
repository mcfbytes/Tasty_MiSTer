// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace mister::app {
class CoreOptionCells;
class SessionBindings;
class SessionMachine;
struct SessionTally;
}

namespace mister::proto::link {
class Wire;
}

namespace mister::app {

struct MountCtx {
    proto::link::Wire& wire;
    const SessionBindings& bindings;
    SessionMachine& machine;
    SessionTally& tally;
    CoreOptionCells& options;
};

}
