// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/opt_ref.h"

namespace mister::app::recents {
class UiWriteLane;
}

namespace mister::svc {
class Vfs;
}

namespace mister::app {

struct MapSources {
    infra::OptRef<const svc::Vfs> files{};
    infra::OptRef<recents::UiWriteLane> writes{};
};

}
