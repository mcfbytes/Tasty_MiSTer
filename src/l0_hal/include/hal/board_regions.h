// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <span>

#include "hal/aperture_region.h"
#include "hal/axi.h"
#include "hal/hps_ddr_region.h"
#include "hal/node_region.h"
#include "hal/phys_region.h"
#include "hal/region_id.h"

namespace mister::hal {

class BoardRegions {
public:
    [[nodiscard]] static constexpr std::optional<ApertureRegion> aperture_region(
        std::span<const RegionDecl> rows,
        RegionId id
    ) noexcept {
        const Row found = sourced_row(rows, id);
        if (found.row == nullptr || found.side != ApertureSide::Inside)
            return std::nullopt;
        return ApertureRegion{*found.row};
    }

    [[nodiscard]] static constexpr std::optional<HpsDdrRegion> hps_region(
        std::span<const RegionDecl> rows,
        RegionId id
    ) noexcept {
        const Row found = sourced_row(rows, id);
        if (found.row == nullptr || found.side != ApertureSide::Below)
            return std::nullopt;
        return HpsDdrRegion{*found.row};
    }

    [[nodiscard]] static constexpr std::optional<NodeRegion> node_region(
        std::span<const RegionDecl> rows,
        RegionId id
    ) noexcept {
        const Row found = sourced_row(rows, id);
        if (found.row == nullptr || found.side != ApertureSide::OwnNode)
            return std::nullopt;
        return NodeRegion{*found.row, row_of(rows, id).uio_name};
    }

private:
    struct Row {
        const PhysRegion* row;
        ApertureSide side;
    };

    [[nodiscard]] static constexpr Row sourced_row(
        std::span<const RegionDecl> r,
        RegionId id
    ) noexcept {
        if (r.size() != kRegionCount)
            return Row{nullptr, ApertureSide::Inside};
        const RegionDecl& row = row_of(r, id);
        if (row.region.len == regions::kLenUnsourced)
            return Row{nullptr, ApertureSide::Inside};
        return Row{&row.region, row.side};
    }
};

}
