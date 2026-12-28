// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "cores/core_profile.h"
#include "cores/core.h"
#include "cores/mailbox_rows.h"
#include "cores/role_row.h"
#include "infra/seat.h"

namespace mister::cores {

namespace detail {

struct MailboxRole {
    TASTY_SEAT_RESIDENT(RT);

    void service(Core& c, proto::link::Wire& wire) const noexcept {
        if (const auto r = c.mailbox_rows())
            r->service_mailbox_tick(wire);
    }
};

}

template <const CoreProfile& kProfile>
inline constexpr detail::RoleRow<kProfile, detail::MailboxRole> kMailboxTick{};

}
