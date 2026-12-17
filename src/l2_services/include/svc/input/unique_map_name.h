// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>

#include "infra/fixed_str.h"
#include "infra/prelude.h"

namespace mister::svc::input {

inline constexpr std::size_t kUniqueNameChars = 127;
using UniqueMapName = FixedStr<kUniqueNameChars + 1, StrFit::Clip>;

}
