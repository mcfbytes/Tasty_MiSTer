// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/opt_ref.h"

namespace mister::proto::link {
class CoreSession;
}

namespace mister::cores {

class ICoreInitHost;
class Core;

struct CoreInitContext {
    proto::link::CoreSession& session;
    ICoreInitHost& host;
    infra::OptRef<Core> core{};
};

}
