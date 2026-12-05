// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string_view>

#include "hal/fact.h"
#include "os/mmio_region.h"
#include "os/types.h"

namespace mister::hal {

enum class DevMem : std::uint8_t { Kept, Renounced };

struct ApertureNodeDecl {
    std::string_view uio_name;
    os::PhysAddr base{};
    Fact<os::MmioRegion::Attr> map = kUnmeasured;
    DevMem dev_mem = DevMem::Kept;
};

}
