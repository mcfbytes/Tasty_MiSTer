// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/opt_ref.h"

namespace mister::app::recents {
class UiWriteLane;
}

namespace mister::svc {
class Vfs;
}

namespace mister::ui {

struct MapSources {
    infra::OptRef<const svc::Vfs> files{};
    infra::OptRef<app::recents::UiWriteLane> writes{};
};

}
