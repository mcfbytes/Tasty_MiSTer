// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "cores/save_owners.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/xthread/wake_flag.h"

namespace mister::cores {

struct ServantPosts {
    infra::OptRef<SaveOwnersCell> save_owners{};
    infra::OptRef<xthread::WakeFlag> main_wake{};
};

}
