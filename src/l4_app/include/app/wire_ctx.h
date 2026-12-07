// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace mister::app {
class FencedCoreSignals;
struct SessionTally;
}

namespace mister::proto::link {
class BlockSlots;
class CoreSession;
}

namespace mister::app {

struct WireCtx {
    FencedCoreSignals& signals;
    proto::link::CoreSession& session;
    proto::link::BlockSlots& slots;
    SessionTally& tally;
};

}
