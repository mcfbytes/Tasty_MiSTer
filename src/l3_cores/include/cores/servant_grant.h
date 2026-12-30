// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>

#include "cores/remount_asked.h"
#include "cores/servant_posts.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/xthread/wake_flag.h"
#include "os/clock.h"
#include "proto/link/reply_source.h"

namespace mister::svc {
class Vfs;
}

namespace mister::cores {

struct ServantGrant {
    const svc::Vfs& vfs;
    infra::OptRef<xthread::WakeFlag> activity{};
    infra::OptRef<const os::IClock> clock{};
    infra::OptRef<RemountCell> remount{};
    infra::OptRef<proto::link::IReplySource> replies{};
    ServantPosts posts{};
    std::string_view home{};
};

}
