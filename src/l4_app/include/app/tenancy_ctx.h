// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace mister::app {
class LinkBinder;
class SessionBindings;
class SessionMachine;
struct SessionTally;
}

namespace mister::proto::link {
class BlockSlots;
class CoreSession;
}

namespace mister::app {

struct TenancyCtx {
    LinkBinder& binder;
    proto::link::CoreSession& session;
    const SessionBindings& bindings;
    SessionMachine& machine;
    proto::link::BlockSlots& slots;
    SessionTally& tally;
};

}
