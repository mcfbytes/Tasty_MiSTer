// SPDX-License-Identifier: GPL-3.0-or-later
#include "capture_block.h"

#include <utility>

#include "hal/board_regions.h"
#include "hal/fpga_memory.h"
#include "infra/prelude.h"

namespace mister::fw {

using namespace mister;

CaptureBlock::CaptureBlock(
    const BootParts& plat,
    const app::VideoGeometryCell& geometry,
    OpenVerdict& verdict
) noexcept
    : frame_src_(open_source_(plat, geometry, verdict)) {}

CaptureBlock::Parts CaptureBlock::parts() noexcept {
    return Parts{
        .shots = shots_,
        .source = frame_src_ ? infra::OptRef<app::capture::IFrameSource>{*frame_src_}
                             : infra::OptRef<app::capture::IFrameSource>{},
    };
}

std::optional<app::capture::ScalerFrameSource> CaptureBlock::open_source_(
    const BootParts& plat,
    const app::VideoGeometryCell& geometry,
    OpenVerdict& verdict
) noexcept {
    const auto region = hal::BoardRegions::aperture_region(plat.regions, hal::RegionId::ScalerOut);
    if (!region)
        return std::nullopt;
    auto w = hal::FpgaMemory::map(*region, os::MmioRegion::Access::ReadOnly);
    if (!w) {
        verdict.refuse("screenshot: FpgaMemory::map(scaler-out)", w.error());
        return std::nullopt;
    }
    return std::optional<app::capture::ScalerFrameSource>{std::in_place, std::move(*w), geometry};
}

}
