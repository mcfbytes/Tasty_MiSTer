// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>

#include "app/pcm/companion_bind.h"
#include "cores/save_owners.h"
#include "cores/servant_settled.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/inbox.h"
#include "infra/xthread/park_wake.h"

namespace mister::app::pcm {

struct CompanionWires {
    TASTY_SEAT_EXEMPT(boot);
    static constexpr std::size_t kBindDepth = 4;
    using Binds = xthread::
        Inbox<CompanionBind, kBindDepth, xthread::EventFdKick, SeatTag::Main, SeatTag::Pcm>;

    explicit CompanionWires(xthread::WakeRef<SeatTag::Pcm> servant_wake) noexcept
        : binds(servant_wake) {}

    CompanionWires(const CompanionWires&) = delete;
    CompanionWires& operator=(const CompanionWires&) = delete;

    Binds binds;
    cores::SaveOwnersCell save_owners{};

    cores::ServantSettledCell settled{};
};

}
