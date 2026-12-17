// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/unique_fd.h"

namespace mister::os {

[[nodiscard]] Ex<void> try_lock(const UniqueFd& fd) noexcept;

[[nodiscard]] Ex<void> unlock(const UniqueFd& fd) noexcept;

}
