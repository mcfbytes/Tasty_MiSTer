// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "cores/ide/ide_geometry_rule.h"
#include "svc/disk_geometry.h"

namespace mister::svc {
class IDiskImage;
}

namespace mister::cores::ide {

class HeaderGeometry final : public IGeometryRule {
public:
    [[nodiscard]] svc::DiskGeometry guess(svc::IDiskImage& image) const noexcept override;
};

inline constexpr HeaderGeometry kHeaderGeometry{};

}
