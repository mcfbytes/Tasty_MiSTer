// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/opt_ref.h"

namespace mister::app {

class IConfigFollower;

struct UiPassWork {
    bool link_events = false;
    bool menu_keys = false;

    bool playlist = false;

    infra::OptRef<IConfigFollower> follower{};
};

}
