// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "cores/ide/ide_geometry_rule.h"
#include "svc/disk_geometry.h"

namespace mister::svc {
class IDiskImage;
}

namespace mister::cores::ide {

class ImageGeometry final : public IGeometryRule {
public:
    [[nodiscard]] svc::DiskGeometry guess(svc::IDiskImage&) const noexcept override { return {}; }
};

inline constexpr ImageGeometry kImageGeometry{};

}
