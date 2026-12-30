// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cerrno>

#include "infra/errno.h"
#include "infra/error.h"
#include "infra/prelude.h"

namespace mister::svc::detail {

[[nodiscard]] inline bool no_space(const Error& e) noexcept {
    return e.code == Errc::os
        && (e.os_errno() == infra::Errno{ENOSPC} || e.os_errno() == infra::Errno{EDQUOT});
}

}
