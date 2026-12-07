// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace mister::app {
class CoreOptionCells;
class LinkBinder;
class SessionBindings;
class SessionMachine;
struct SessionTally;
}

namespace mister::app {

struct MountCtx {
    LinkBinder& binder;
    const SessionBindings& bindings;
    SessionMachine& machine;
    SessionTally& tally;
    CoreOptionCells& options;
};

}
