// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/percent.h"

namespace mister::app {

struct Percents {
    infra::Percent open{};
    infra::Percent under{};

    friend constexpr bool operator==(Percents, Percents) = default;
};

}
