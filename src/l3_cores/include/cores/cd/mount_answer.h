// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <expected>

#include "cores/mount_state.h"
#include "infra/error.h"
#include "infra/prelude.h"

namespace mister::cores::cd {

[[nodiscard]] constexpr Error mount_declined(infra::ErrorSite site) noexcept {
    return Error{Errc::would_block, site, 0};
}

[[nodiscard]] constexpr Ex<MountState> mount_answer_of(const Error& refusal) noexcept {
    if (refusal.code == Errc::would_block)
        return MountState::Pending;
    return std::unexpected(refusal);
}

}
