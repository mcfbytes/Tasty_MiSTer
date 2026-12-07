// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>

#include "hal/phys_region.h"

namespace mister::hal {

class NodeRegion {
public:
    [[nodiscard]] constexpr const PhysRegion& region() const noexcept { return r_; }

    [[nodiscard]] constexpr std::string_view uio_name() const noexcept { return uio_name_; }

private:
    friend class BoardRegions;

    constexpr NodeRegion(PhysRegion r, std::string_view uio_name) noexcept
        : r_(r),
          uio_name_(uio_name) {}

    PhysRegion r_;
    std::string_view uio_name_;
};

}
