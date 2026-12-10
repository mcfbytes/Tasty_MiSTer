// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/prelude.h"
#include "infra/unique_fd.h"

namespace mister::os::detail {

[[nodiscard]] Ex<UniqueFd> open_key_device(const char* name) noexcept;

}
