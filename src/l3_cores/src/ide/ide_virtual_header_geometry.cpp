// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/ide/ide_virtual_header_geometry.h"

#include "cores/ide/ide_header_geometry.h"
#include "infra/ascii.h"
#include "svc/disk_image.h"

namespace mister::cores::ide {

namespace {

constexpr std::string_view kHardFileExtension = ".hdf";

}

svc::DiskGeometry VirtualHeaderGeometry::guess(svc::IDiskImage& image) const noexcept {
    return kHeaderGeometry.guess(image);
}

svc::DiskGeometryGuess VirtualHeaderGeometry::guess_named(
    svc::IDiskImage& image,
    std::string_view path
) const noexcept {
    if (auto found = svc::guess_disk(image, infra::iends_with(path, kHardFileExtension)))
        return *found;
    return svc::DiskGeometryGuess{svc::calc_disk_geometry(image.size()), {}};
}

}
