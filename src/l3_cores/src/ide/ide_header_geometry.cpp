// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/ide/ide_header_geometry.h"

#include "svc/disk_image.h"

namespace mister::cores::ide {

svc::DiskGeometry HeaderGeometry::guess(svc::IDiskImage& image) const noexcept {
    if (const auto found = svc::guess_disk_geometry(image, false))
        return *found;
    return svc::calc_disk_geometry(image.size());
}

}
