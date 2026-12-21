// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>

#include "svc/disk_geometry.h"

namespace mister::svc {
class IDiskImage;
}

namespace mister::cores::ide {

class IGeometryRule {
public:
    virtual ~IGeometryRule() = default;

    [[nodiscard]] virtual svc::DiskGeometry guess(svc::IDiskImage& image) const noexcept = 0;

    [[nodiscard]] virtual svc::DiskGeometryGuess guess_named(
        svc::IDiskImage& image,
        std::string_view
    ) const noexcept {
        return svc::DiskGeometryGuess{guess(image), {}};
    }

protected:
    IGeometryRule() = default;
    IGeometryRule(const IGeometryRule&) = default;
    IGeometryRule& operator=(const IGeometryRule&) = default;
};

}
