// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <span>

#include "infra/error.h"
#include "infra/prelude.h"
#include "tasty_args.h"

namespace mister::fw {

[[nodiscard]] Ex<TastyArgs> parse_tasty_args(std::span<const char* const> argv) noexcept;

}
