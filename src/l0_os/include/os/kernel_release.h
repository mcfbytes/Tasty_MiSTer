// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/fixed_str.h"
#include "infra/prelude.h"

namespace mister::os {

using KernelRelease = FixedStr<64, StrFit::Clip>;

}
