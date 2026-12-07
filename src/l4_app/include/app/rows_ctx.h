// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace mister::app {
class LinkBinder;
class SessionBindings;
}

namespace mister::proto::link {
class CoreSession;
}

namespace mister::app {

struct RowsCtx {
    proto::link::CoreSession& session;
    SessionBindings& bindings;
    LinkBinder& binder;
};

}
