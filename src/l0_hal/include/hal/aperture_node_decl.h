// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>

#include "hal/fact.h"
#include "os/mmio_region.h"
#include "os/types.h"

namespace mister::hal {

struct ApertureNodeDecl {
    std::string_view uio_name;
    os::PhysAddr base{};
    Fact<os::MmioRegion::Attr> map = kUnmeasured;
};

}
