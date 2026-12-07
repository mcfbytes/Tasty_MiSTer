// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/opt_ref.h"

namespace mister::app {
class CoreTenancy;
class LinkBinder;
class SessionBindings;
struct SessionTally;
class SlotBindings;
}

namespace mister::proto::link {
class CoreSession;
class FrameRoute;
}

namespace mister::app {

struct TransferCtx {
    const proto::link::CoreSession& session;
    LinkBinder& binder;
    const SessionBindings& bindings;
    SlotBindings& slot_bindings;
    const CoreTenancy& tenancy;
    SessionTally& tally;
    infra::OptRef<proto::link::FrameRoute> frames;
};

}
