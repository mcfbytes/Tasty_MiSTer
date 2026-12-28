// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace mister::app {
class FencedCoreSignals;
struct SessionTally;
}

namespace mister::proto::link {
class BlockSlots;
class CoreSession;
class Wire;
}

namespace mister::app {

struct WireCtx {
    proto::link::Wire& wire;
    FencedCoreSignals& signals;
    proto::link::CoreSession& session;
    proto::link::BlockSlots& slots;
    SessionTally& tally;
};

}
