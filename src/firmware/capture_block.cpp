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
    CaptureWires& wires,
    OpenVerdict& verdict
) noexcept
    : wires_{wires},
      frame_src_(open_source_(plat, geometry, verdict)) {}

CaptureBlock::Parts CaptureBlock::parts() noexcept {
    return Parts{
        .shots = wires_.shots_,
        .source = frame_src_ ? infra::OptRef<app::capture::IFrameSource>{*frame_src_}
                             : infra::OptRef<app::capture::IFrameSource>{},
    };
}

std::optional<app::capture::ScalerFrameSource> CaptureBlock::open_source_(
    const BootParts& plat,
    const app::VideoGeometryCell& geometry,
    OpenVerdict& verdict
) noexcept {
    auto w = map_scaler_out_(plat);
    if (!w)
        return std::nullopt;
    if (!*w) {
        verdict.refuse("screenshot: FpgaMemory::map(scaler-out)", w->error());
        return std::nullopt;
    }
    return std::optional<app::capture::ScalerFrameSource>{std::in_place, std::move(**w), geometry};
}

std::optional<Ex<hal::FpgaMemory>> CaptureBlock::map_scaler_out_(const BootParts& plat) noexcept {
    constexpr auto kRead = os::MmioRegion::Access::ReadOnly;
    if (const auto in = hal::BoardRegions::aperture_region(
            plat.regions,
            hal::RegionId::ScalerOut
        )) {
        return hal::FpgaMemory::map(*in, kRead);
    }
    if (const auto own = hal::BoardRegions::node_region(plat.regions, hal::RegionId::ScalerOut)) {
        return hal::FpgaMemory::map_own_node(*own, kRead);
    }
    return std::nullopt;
}

}
