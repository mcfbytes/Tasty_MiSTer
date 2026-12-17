// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>

#include "svc/types.h"

namespace mister::svc::input {

inline constexpr std::size_t kDownWords = 14;
using HeldKeys = KeyDownSet<kDownWords>;

}
