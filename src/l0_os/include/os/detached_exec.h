// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <span>

#include "infra/error.h"
#include "infra/prelude.h"

namespace mister::os {

void restore_signals_for_exec() noexcept;

[[nodiscard]] Error detach_and_exec(
    const char* program,
    std::span<const char* const> argv
) noexcept;

}
