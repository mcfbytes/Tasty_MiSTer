// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>

#include "cores/ide/ide_geometry_rule.h"
#include "svc/disk_geometry.h"

namespace mister::svc {
class IDiskImage;
}

namespace mister::cores::ide {

class VirtualHeaderGeometry final : public IGeometryRule {
public:
    [[nodiscard]] svc::DiskGeometry guess(svc::IDiskImage& image) const noexcept override;

    [[nodiscard]] svc::DiskGeometryGuess guess_named(
        svc::IDiskImage& image,
        std::string_view path
    ) const noexcept override;
};

inline constexpr VirtualHeaderGeometry kVirtualHeaderGeometry{};

}
